#include <mapnative/util/environment.hpp>
#include "atlas_controller.hpp"
#include "atlas_fonts.hpp"

#include <QFutureWatcher>
#include <QPromise>
#include <QThreadPool>

#include <QDebug>
#include <QClipboard>
#include <QDateTime>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QPair>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <QRandomGenerator>
#ifdef MAPNATIVE_HISTORY_HAVE_TTS
#include <QLocale>
#include <QTextToSpeech>
#endif

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTileSize = 512.0;

double mercatorY(double latitudeDegrees) {
    const double lat = std::clamp(latitudeDegrees, -85.05112878, 85.05112878) * kPi / 180.0;
    return std::log(std::tan(kPi / 4.0 + lat / 2.0));
}

double inverseMercatorY(double y) {
    return (2.0 * std::atan(std::exp(y)) - kPi / 2.0) * 180.0 / kPi;
}

QString chineseYearNumber(int number) {
    if (number <= 0) return QString::number(number);
    if (number == 1) return QStringLiteral("元");
    static const QString digits[] = {QString(), QStringLiteral("一"), QStringLiteral("二"),
                                     QStringLiteral("三"), QStringLiteral("四"), QStringLiteral("五"),
                                     QStringLiteral("六"), QStringLiteral("七"), QStringLiteral("八"),
                                     QStringLiteral("九")};
    if (number < 10) return digits[number];
    if (number < 20) return QStringLiteral("十") + (number % 10 ? digits[number % 10] : QString());
    if (number < 100)
        return digits[number / 10] + QStringLiteral("十") + (number % 10 ? digits[number % 10] : QString());
    return QString::number(number);
}

double haversineKm(double lat1, double lon1, double lat2, double lon2) {
    const double dLat = (lat2 - lat1) * kPi / 180.0;
    const double dLon = (lon2 - lon1) * kPi / 180.0;
    const double a = std::sin(dLat / 2.0) * std::sin(dLat / 2.0) +
                     std::cos(lat1 * kPi / 180.0) * std::cos(lat2 * kPi / 180.0) *
                         std::sin(dLon / 2.0) * std::sin(dLon / 2.0);
    return 6371.0 * 2.0 * std::atan2(std::sqrt(a), std::sqrt(1.0 - a));
}

bool sameStop(const QJsonObject& a, const QJsonObject& b) {
    const auto nameA = a.value("ancientZh").toString();
    const auto nameB = b.value("ancientZh").toString();
    if (!nameA.isEmpty() && !nameB.isEmpty()) return nameA == nameB;
    const auto x = a.value("coord").toArray(), y = b.value("coord").toArray();
    if (x.size() != 2 || y.size() != 2) return false;
    const double dLon = (x.at(0).toDouble() - y.at(0).toDouble()) *
                        std::cos((x.at(1).toDouble() + y.at(1).toDouble()) * kPi / 360.0);
    return std::hypot(dLon, x.at(1).toDouble() - y.at(1).toDouble()) < 0.35;
}

QPair<int, int> stopSpan(const QJsonArray& stops) {
    int first = std::numeric_limits<int>::max();
    int last = std::numeric_limits<int>::min();
    for (const QJsonValue& value : stops) {
        const QJsonValue year = value.toObject().value(QStringLiteral("year"));
        if (!year.isDouble()) continue;
        first = std::min(first, year.toInt());
        last = std::max(last, year.toInt());
    }
    if (first == std::numeric_limits<int>::max()) return {0, 0};
    return {first, last};
}

QString dailyProgressFilePath() {
    QString directory = qEnvironmentVariable(MAPNATIVE_ENV_KEY(HISTORY_PROGRESS_DIR));
    if (directory.isEmpty())
        directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (directory.isEmpty()) directory = QDir::tempPath();
    QDir().mkpath(directory);
    return QDir(directory).filePath(QStringLiteral("daily-best.json"));
}

QString dailyProgressKey() {
    return QDate::currentDate().toString(QStringLiteral("yyyyMMdd"));
}

int readDailyBestScore() {
    QFile file(dailyProgressFilePath());
    if (!file.open(QIODevice::ReadOnly)) return 0;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    return document.object().value(dailyProgressKey()).toInt(0);
}

void writeDailyBestScore(int score) {
    const QString path = dailyProgressFilePath();
    QJsonObject progress;
    QFile input(path);
    if (input.open(QIODevice::ReadOnly))
        progress = QJsonDocument::fromJson(input.readAll()).object();
    input.close();
    if (score <= progress.value(dailyProgressKey()).toInt(0)) return;
    progress.insert(dailyProgressKey(), score);
    QFile output(path);
    if (output.open(QIODevice::WriteOnly | QIODevice::Truncate))
        output.write(QJsonDocument(progress).toJson(QJsonDocument::Compact));
}

bool pointInRing(const QJsonArray& ring, double longitude, double latitude) {
    bool inside = false;
    for (int i = 0, j = static_cast<int>(ring.size()) - 1; i < static_cast<int>(ring.size()); j = i++) {
        const QJsonArray a = ring.at(i).toArray();
        const QJsonArray b = ring.at(j).toArray();
        if (a.size() < 2 || b.size() < 2) continue;
        const double xi = a.at(0).toDouble(), yi = a.at(1).toDouble();
        const double xj = b.at(0).toDouble(), yj = b.at(1).toDouble();
        const bool intersects = ((yi > latitude) != (yj > latitude)) &&
                                (longitude < (xj - xi) * (latitude - yi) / (yj - yi + 1e-12) + xi);
        if (intersects) inside = !inside;
    }
    return inside;
}

bool pointInPolygonGeometry(const QJsonObject& geometry, double longitude, double latitude) {
    const QString type = geometry.value(QStringLiteral("type")).toString();
    const QJsonArray coordinates = geometry.value(QStringLiteral("coordinates")).toArray();
    if (type == QStringLiteral("Polygon")) {
        if (coordinates.isEmpty()) return false;
        if (!pointInRing(coordinates.at(0).toArray(), longitude, latitude)) return false;
        for (int i = 1; i < coordinates.size(); ++i) {
            if (pointInRing(coordinates.at(i).toArray(), longitude, latitude)) return false;
        }
        return true;
    }
    if (type == QStringLiteral("MultiPolygon")) {
        for (const QJsonValue& polygonValue : coordinates) {
            const QJsonArray polygon = polygonValue.toArray();
            if (polygon.isEmpty()) continue;
            if (!pointInRing(polygon.at(0).toArray(), longitude, latitude)) continue;
            bool inHole = false;
            for (int i = 1; i < polygon.size(); ++i) {
                if (pointInRing(polygon.at(i).toArray(), longitude, latitude)) {
                    inHole = true;
                    break;
                }
            }
            if (!inHole) return true;
        }
    }
    return false;
}

QJsonArray filterLayer(const QString& layer) {
    QJsonArray getLayer;
    getLayer.append(QStringLiteral("get"));
    getLayer.append(QStringLiteral("layer"));
    return QJsonArray{QStringLiteral("=="), getLayer, layer};
}

QJsonArray getProperty(const QString& property) {
    return QJsonArray{QStringLiteral("get"), property};
}

QJsonObject labelLayout(int size, const QJsonArray& fonts, int maxWidth = 0) {
    QJsonObject layout{
        {QStringLiteral("text-field"), getProperty(QStringLiteral("label"))},
        {QStringLiteral("text-size"), size},
        {QStringLiteral("text-font"), fonts},
        {QStringLiteral("text-padding"), 3},
    };
    if (maxWidth > 0) layout.insert(QStringLiteral("text-max-width"), maxWidth);
    return layout;
}

QJsonObject labelPaint(const QString& color, const QString& haloColor, double haloWidth) {
    return QJsonObject{
        {QStringLiteral("text-color"), color},
        {QStringLiteral("text-halo-color"), haloColor},
        {QStringLiteral("text-halo-width"), haloWidth},
    };
}

QJsonObject emptyCollection() {
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("FeatureCollection")},
                       {QStringLiteral("features"), QJsonArray{}}};
}

bool visibleAtYear(const QJsonObject& properties, int year) {
    const QJsonValue appear = properties.value(QStringLiteral("appear"));
    const QJsonValue vanish = properties.value(QStringLiteral("vanish"));
    if (appear.isDouble() && year < appear.toInt()) return false;
    if (vanish.isDouble() && year >= vanish.toInt()) return false;
    return true;
}

bool corridorActive(const QJsonObject& p, int year) {
    return visibleAtYear(p, year) && p.value("from").toInt(year) <= year && year <= p.value("to").toInt(year);
}

bool offlineCaption(const QString& label) {
    return !label.isEmpty() && std::all_of(label.cbegin(), label.cend(), [](QChar ch) {
        return ch.script() == QChar::Script_Han;
    });
}

// Anchor each optional caption to a real waypoint. Its index resolves to the original line on click.
QJsonObject corridorLabels(const QJsonObject& routes) {
    QJsonArray labels;
    for (const auto& value : routes.value("features").toArray()) {
        auto feature = value.toObject();
        const auto geometry = feature.value("geometry").toObject();
        const auto points = geometry.value("coordinates").toArray();
        if (geometry.value("type").toString() != "LineString" || points.isEmpty()) continue;
        // The offline map renderer only supplies CJK glyphs. Keep other names in search and cards.
        const auto label = feature.value("properties").toObject().value("label").toString();
        if (!offlineCaption(label)) continue;
        feature.insert("geometry", QJsonObject{{"type", "Point"}, {"coordinates", points.at(points.size() / 2)}});
        labels.append(feature);
    }
    return {{"type", "FeatureCollection"}, {"features", labels}};
}

QJsonObject layerOptions(QJsonObject layout, bool visible) {
    layout.insert(QStringLiteral("visibility"),
                  visible ? QStringLiteral("visible") : QStringLiteral("none"));
    return layout;
}

} // namespace

AtlasController::AtlasController(QObject* parent)
    : QObject(parent) {
    playTimer_ = new QTimer(this);
    playTimer_->setTimerType(Qt::PreciseTimer);
    connect(playTimer_, &QTimer::timeout, this, &AtlasController::playTick);
    personTimer_ = new QTimer(this);
    personTimer_->setTimerType(Qt::PreciseTimer);
    connect(personTimer_, &QTimer::timeout, this, &AtlasController::personPlayTick);
#ifdef MAPNATIVE_HISTORY_HAVE_TTS
    speech_ = new QTextToSpeech(this);
    connect(speech_, &QTextToSpeech::stateChanged, this, [this](QTextToSpeech::State state) {
        const bool speaking = state == QTextToSpeech::Speaking;
        if (ttsSpeaking_ != speaking) {
            ttsSpeaking_ = speaking;
            emit ttsChanged();
        }
    });
#endif
}

QString AtlasController::formatYear(int year) {
    if (year < 0) return QStringLiteral("公元前%1年").arg(-year);
    if (year > 0) return QStringLiteral("公元%1年").arg(year);
    return QStringLiteral("公元1年");
}

QString AtlasController::yearLabel() const {
    if (locale_ == QStringLiteral("en")) {
        if (year_ < 0) return QStringLiteral("%1 BCE").arg(-year_);
        return QStringLiteral("%1 CE").arg(year_);
    }
    return formatYear(year_);
}

bool AtlasController::fail(const QString& message, QString* error) {
    error_ = message;
    if (error) *error = message;
    return false;
}

bool AtlasController::readJson(const QString& path, QJsonDocument* document, QByteArray* raw) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        fail(QStringLiteral("Cannot open %1: %2").arg(path, file.errorString()), nullptr);
        return false;
    }
    QJsonParseError parseError;
    const auto bytes = file.readAll();
    *document = QJsonDocument::fromJson(bytes, &parseError);
    if (raw) *raw = bytes;
    if (parseError.error != QJsonParseError::NoError) {
        fail(QStringLiteral("Invalid JSON in %1 at offset %2: %3")
                 .arg(path)
                 .arg(parseError.offset)
                 .arg(parseError.errorString()),
             nullptr);
        return false;
    }
    return true;
}

bool AtlasController::readLayer(const QString& name, QJsonObject* layer) {
    QJsonDocument document;
    if (!readJson(dataDir_ + QStringLiteral("/layers/") + name + QStringLiteral(".geojson"), &document))
        return false;
    if (!document.isObject()) {
        fail(QStringLiteral("Layer is not a JSON object: %1").arg(name), nullptr);
        return false;
    }
    *layer = document.object();
    return true;
}

bool AtlasController::resolveYear(int year, QJsonObject* dynasty, QJsonObject* phase, QString* snapKey) {
    for (int i = dynasties_.size() - 1; i >= 0; --i) {
        const QJsonObject candidate = dynasties_.at(i).toObject();
        if (year >= candidate.value(QStringLiteral("fromYear")).toInt()) {
            *dynasty = candidate;
            break;
        }
    }
    if (dynasty->isEmpty()) {
        fail(QStringLiteral("No dynasty covers year %1").arg(year), nullptr);
        return false;
    }
    const QJsonArray phases = dynasty->value(QStringLiteral("phases")).toArray();
    *phase = QJsonObject{};
    for (const QJsonValue& value : phases) {
        const QJsonObject candidate = value.toObject();
        if (year < candidate.value(QStringLiteral("until")).toInt()) {
            *phase = candidate;
            break;
        }
    }
    if (phase->isEmpty() && !phases.isEmpty()) *phase = phases.last().toObject();
    *snapKey = phase->value(QStringLiteral("snap")).toString();
    if (snapKey->isEmpty())
        *snapKey = QStringLiteral("s_%1").arg(dynasty->value(QStringLiteral("key")).toString());
    return true;
}

bool AtlasController::loadSnapshot(const QString& snapKey, QJsonObject* snapshot) {
    if (auto* cached = snapshotCache_.object(snapKey)) {
        *snapshot = cached->object;
        return true;
    }
    const QString path = dataDir_ + QStringLiteral("/snapshots/") + snapKey + QStringLiteral(".geojson");
    if (!QFileInfo::exists(path)) {
        fail(QStringLiteral("Snapshot '%1' is not available. Dataset coverage: %2 - %3.")
                 .arg(snapKey)
                 .arg(formatYear(minYear_), formatYear(maxYear_)),
             nullptr);
        return false;
    }
    QJsonDocument document;
    QByteArray raw;
    if (!readJson(path, &document, &raw)) return false;
    if (!document.isObject()) {
        fail(QStringLiteral("Snapshot is not a JSON object: %1").arg(path), nullptr);
        return false;
    }
    const QJsonObject object = document.object();
    if (object.value(QStringLiteral("type")).toString() != QStringLiteral("FeatureCollection")) {
        fail(QStringLiteral("Snapshot is not a FeatureCollection: %1").arg(path), nullptr);
        return false;
    }
    snapshotCache_.insert(snapKey, new Snapshot{object, raw});
    *snapshot = object;
    return true;
}

QJsonObject AtlasController::filtered(const QJsonObject& collection,
                                      const std::function<bool(const QJsonObject&)>& keep) const {
    QJsonObject result = collection;
    QJsonArray features;
    for (const QJsonValue& value : collection.value(QStringLiteral("features")).toArray()) {
        const QJsonObject feature = value.toObject();
        if (keep(feature)) features.append(feature);
    }
    result.insert(QStringLiteral("features"), features);
    result.remove(QStringLiteral("bbox"));
    return result;
}

QJsonObject AtlasController::labelData() const {
    QJsonArray features;
    for (const QJsonValue& value : snapshot_.value(QStringLiteral("features")).toArray()) {
        const QJsonObject feature = value.toObject();
        const QJsonObject properties = feature.value(QStringLiteral("properties")).toObject();
        const QJsonArray anchor = properties.value(QStringLiteral("anchor")).toArray();
        if (anchor.size() != 2 || properties.value(QStringLiteral("label")).toString().isEmpty()) continue;
        features.append(QJsonObject{
            {QStringLiteral("type"), QStringLiteral("Feature")},
            {QStringLiteral("geometry"),
             QJsonObject{{QStringLiteral("type"), QStringLiteral("Point")},
                         {QStringLiteral("coordinates"), anchor}}},
            {QStringLiteral("properties"), properties},
        });
    }
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("FeatureCollection")},
                       {QStringLiteral("features"), features}};
}

QJsonObject AtlasController::ghostData() const {
    return previousSnapshot_.isEmpty() ? emptyCollection() : previousSnapshot_;
}

QString AtlasController::corridorGroupForProperties(const QJsonObject& properties) const {
    const QString kind = properties.value(QStringLiteral("kind")).toString();
    if (kind == QStringLiteral("road")) {
        const QString key = properties.value(QStringLiteral("key")).toString();
        if (key.startsWith(QStringLiteral("silk"))) return QStringLiteral("silk_land");
        if (key == QStringLiteral("zhidao")) return QStringLiteral("zhidao");
    }
    return kind;
}

QJsonObject AtlasController::corridorsForYear(int year) const {
    return indexedForYear(corridors_, QStringLiteral("corridor"), year);
}

QJsonObject AtlasController::indexedForYear(const QJsonObject& source, const QString& group, int year) const {
    // Map hits may lose numeric properties. Carry a string key back to the original record.
    const auto features = source.value(QStringLiteral("features")).toArray();
    QJsonArray visible;
    for (qsizetype i = 0; i < features.size(); ++i) {
        auto feature = features.at(i).toObject();
        auto p = feature.value(QStringLiteral("properties")).toObject();
        if (group == "corridor") {
            const auto routeGroup = corridorGroupForProperties(p);
            if (!corridorActive(p, year) || (!corridorFocus_.isEmpty() && routeGroup != corridorFocus_)) continue;
            p.insert("_routeGroup", routeGroup);
        } else if (!visibleAtYear(p, year)) continue;
        if ((group == "settlement" || group == "milestone") && p.value("dynasty").toString() != dynastyKey_) continue;
        if (group == "milestone") {
            if (p.value("layer") == "battle" && p.value("year").toInt() != year) continue;
            if (!offlineCaption(p.value("label").toString())) p.remove("label");
            p.remove("journeys");
            p.remove("pinyinKeys");
        }
        p.insert(QStringLiteral("_atlasGroup"), group);
        p.insert(QStringLiteral("_atlasIndex"), QString::number(i));
        feature.insert(QStringLiteral("properties"), p);
        visible.append(feature);
    }
    auto result = source;
    result.insert(QStringLiteral("features"), visible);
    result.remove(QStringLiteral("bbox"));
    return result;
}

QJsonObject AtlasController::milestonesForYear(int year) const {
    return indexedForYear(milestones_, "milestone", year);
}

QJsonObject AtlasController::hydroForYear(const QJsonObject& source, int year) const {
    return filtered(source, [year](const QJsonObject& feature) {
        return visibleAtYear(feature.value(QStringLiteral("properties")).toObject(), year);
    });
}

QVariantMap AtlasController::sourceParams(const QJsonObject& data) const {
    QVariantMap params;
    params.insert(QStringLiteral("type"), QStringLiteral("geojson"));
    // QMapNative's QVariant -> GeoJSON conversion expects JSON bytes, not a
    // QVariantMap tree (see platform/qt/src/qt_conversion.hpp).
    params.insert(QStringLiteral("data"), QJsonDocument(data).toJson(QJsonDocument::Compact));
    return params;
}

void AtlasController::enableBundledFonts() {
    uiFont_ = AtlasFonts::family(AtlasFonts::Sans);
    if (uiFont_.isEmpty()) uiFont_ = AtlasFonts::family(AtlasFonts::Kai);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    if (!uiFont_.isEmpty()) QFontDatabase::addApplicationFallbackFontFamily(QChar::Script_Han, uiFont_);
#endif
}

void AtlasController::setFontMode(const QString& mode) {
    if (mode == fontMode_ || (mode != QStringLiteral("historical") && mode != QStringLiteral("classic") &&
                              mode != QStringLiteral("modern"))) return;
    fontMode_ = mode;
    if (!dynastyKey_.isEmpty()) updateFonts();
    emit fontModeChanged();
}

QJsonArray AtlasController::fontStack(const QString& layer) const {
    return fontStacks_.value(layer, QJsonArray{QStringLiteral("Microsoft YaHei")});
}

void AtlasController::updateFonts() {
    if (uiFont_.isEmpty()) return; // Other hosts of the shared controller provide their own fonts.
    const auto profile = AtlasFonts::profile(dynastyKey_, fontMode_);
    const auto update = [this](const QString& id, AtlasFonts::Face face) {
        const auto stack = AtlasFonts::stack(face, uiFont_);
        if (fontStacks_.value(id) == stack) return;
        fontStacks_.insert(id, stack);
        if (!styleJson_.isEmpty()) emit layerFontChanged(id, stack.toVariantList());
    };
    update(QStringLiteral("history-polity-label"), profile.title);
    update(QStringLiteral("history-region-label"), profile.region);
    update(QStringLiteral("history-capital-labels"), profile.region);
    update(QStringLiteral("history-settlement-labels"), profile.detail);
    update(QStringLiteral("history-pass-labels"), profile.region);
    update(QStringLiteral("history-hydro-labels"), profile.detail);
    update(QStringLiteral("history-corridor-labels"), profile.detail);
    update("history-milestone-labels", profile.detail);
    update("history-person-labels", profile.detail);
    update(QStringLiteral("history-modern-province-label"),
           fontMode_ == QStringLiteral("classic") ? AtlasFonts::Kai : AtlasFonts::Sans);
    emit fontsChanged();
}

void AtlasController::setViewportSize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    // Qt window dimensions are logical pixels. Both renderers already handle the device scale.
    const int shortSide = std::min(width, height);
    const bool phone = shortSide < 540;
    const bool landscape = width > height;
#ifdef Q_OS_IOS
    const bool tablet = !phone;
#else
    const bool tablet = !phone && (width < 1200 || height < 740);
#endif
    const int extra = std::clamp(qRound((std::min(width / 1280.0, height / 800.0) - 1.0) * 5), 0, 4);
    const int body = phone ? (landscape ? 14 : 15) : tablet ? 16 : 14 + extra;
    if (body != bodySize_) {
        bodySize_ = body;
        emit bodySizeChanged();
    }
    // Keep small places legible while leaving room for long polity names on a phone.
    const int detail = phone ? (landscape ? 12 : 13) : tablet ? 14 : 14 + extra;
    const int capital = phone ? (landscape ? 16 : 17) : tablet ? 19 : 20 + extra;
    const int polity = phone ? (landscape ? 24 : 22) : tablet ? 28 : 32 + 2 * extra;
    const auto update = [this](const QString& id, int size) {
        if (labelSizes_.value(id) == size) return;
        labelSizes_.insert(id, size);
        if (!styleJson_.isEmpty()) emit layerTextSizeChanged(id, size);
    };
    update(QStringLiteral("history-hydro-labels"), detail);
    update(QStringLiteral("history-corridor-labels"), detail);
    update("history-milestone-labels", detail);
    update("history-person-labels", detail);
    update(QStringLiteral("history-settlement-labels"), detail);
    update(QStringLiteral("history-pass-labels"), detail);
    update(QStringLiteral("history-modern-province-label"), detail + 2);
    update(QStringLiteral("history-region-label"), detail + 3);
    update(QStringLiteral("history-capital-labels"), capital);
    update(QStringLiteral("history-polity-label"), polity);
}

void AtlasController::buildStyleJson() {
    QJsonObject sources;
    const auto addSource = [this, &sources](const QString& id, const QJsonObject& data) {
        yearSources_.insert(id, data);
        sources.insert(id, QJsonObject{{QStringLiteral("type"), QStringLiteral("geojson")},
                                       {QStringLiteral("data"), data}});
    };
    addSource(QStringLiteral("atlas"), snapshotData());
    addSource(QStringLiteral("atlas-world"), worldCountries_);
    addSource(QStringLiteral("atlas-labels"), labelData());
    addSource(QStringLiteral("atlas-ghost"), ghostData());
    const auto routes = corridorsForYear(year_);
    addSource("atlas-evidence", indexedForYear(evidence_, "evidence", year_));
    addSource("atlas-corridors", routes);
    addSource("atlas-corridor-labels", corridorLabels(routes));
    addSource("atlas-corridors-focus", corridorFocus_.isEmpty() ? emptyCollection() : routes);
    addSource(QStringLiteral("atlas-settlements"), indexedForYear(settlements_, QStringLiteral("settlement"), year_));
    addSource(QStringLiteral("atlas-milestones"), milestonesForYear(year_));
    addSource(QStringLiteral("atlas-hydro-rivers"), indexedForYear(hydroRivers_, QStringLiteral("river"), year_));
    addSource(QStringLiteral("atlas-hydro-lakes"), indexedForYear(hydroLakes_, QStringLiteral("lake"), year_));
    addSource(QStringLiteral("atlas-hydro-paleo"), hydroForYear(hydroPaleo_, year_));
    addSource(QStringLiteral("atlas-hydro-labels"), hydroForYear(hydroLabels_, year_));
    addSource(QStringLiteral("atlas-passes"), indexedForYear(passes_, QStringLiteral("pass"), year_));
    addSource(QStringLiteral("atlas-modern-provinces"), modernProvinces_);
    addSource(QStringLiteral("atlas-modern-province-areas"), modernProvinceAreas_);
    addSource(QStringLiteral("atlas-modern-province-labels"), modernProvinceLabels_);
    addSource(QStringLiteral("atlas-neighbors"), neighbors_);
    addSource(QStringLiteral("atlas-highlight"), emptyCollection());
    addSource(QStringLiteral("atlas-hover-highlight"), emptyCollection());
    addSource(QStringLiteral("atlas-person-overlay"), emptyCollection());
    addSource(QStringLiteral("atlas-topic-overlay"), emptyCollection());
    const QString terrainPath =
        QDir(dataDir_).absoluteFilePath(QStringLiteral("assets/terrain_relief.webp"));
    const bool hasTerrain = QFileInfo::exists(terrainPath);
    hasTerrain_ = hasTerrain;
    const QString terrainTilesDir = QDir(dataDir_).absoluteFilePath(QStringLiteral("assets/terrain"));
    const bool hasTerrainTiles =
        QFileInfo::exists(QDir(terrainTilesDir).filePath(QStringLiteral("index.json")));
    hasTerrainTiles_ = hasTerrainTiles;
    const auto terrainSourceUrl = [](const QString& file) {
#ifdef Q_OS_WIN
        // Native LocalFileSource strips file:// and passes the remainder to stat().
        // Preserve the drive letter without the extra slash in a Qt file:///C:/ URL.
        return QStringLiteral("file://") + QString::fromLatin1(QUrl::toPercentEncoding(file, "/:"));
#else
        return QUrl::fromLocalFile(file).toString(QUrl::FullyEncoded);
#endif
    };
    if (hasTerrain) {
        const QString terrainUrl = terrainSourceUrl(terrainPath);
        sources.insert(QStringLiteral("atlas-terrain"),
                       QJsonObject{
                           {QStringLiteral("type"), QStringLiteral("image")},
                           {QStringLiteral("url"), terrainUrl},
                           {QStringLiteral("coordinates"),
                            QJsonArray{QJsonArray{59.92, 57.0363}, QJsonArray{148.08, 57.0363},
                                       QJsonArray{148.08, 10.4389}, QJsonArray{59.92, 10.4389}}},
                       });
    }
    if (hasTerrainTiles) {
        const QString tileUrl = terrainSourceUrl(terrainTilesDir) +
                                QStringLiteral("/{z}/{x}/{y}.webp");
        sources.insert(QStringLiteral("atlas-terrain-tiles"),
                       QJsonObject{{QStringLiteral("type"), QStringLiteral("raster")},
                                   {QStringLiteral("tiles"), QJsonArray{tileUrl}},
                                   {QStringLiteral("tileSize"), 512},
                                   {QStringLiteral("minzoom"), 5},
                                   {QStringLiteral("maxzoom"), 7}});
    }

    QJsonArray layers;
    const auto visible = [this](const QString& id) {
        return layerVisibility_.value(id, true);
    };

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-background")},
        {QStringLiteral("type"), QStringLiteral("background")},
        {QStringLiteral("paint"), QJsonObject{{QStringLiteral("background-color"), historicalBoundaries() ? QStringLiteral("#e7dbc1") : QStringLiteral("#b3cdd0")}}},
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-world-fill")},
        {QStringLiteral("type"), QStringLiteral("fill")},
        {QStringLiteral("source"), QStringLiteral("atlas-world")},
        {QStringLiteral("layout"), layerOptions(QJsonObject{}, visible(QStringLiteral("history-world-fill")))},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("fill-color"), historicalBoundaries() ? QStringLiteral("#c9b897") : QStringLiteral("#eadcba")},
                     {QStringLiteral("fill-opacity"), 0.92},
                     {QStringLiteral("fill-outline-color"), QStringLiteral("#a08968")}}},
    });

    if (hasTerrain) {
        layers.append(QJsonObject{
            {QStringLiteral("id"), QStringLiteral("history-terrain")},
            {QStringLiteral("type"), QStringLiteral("raster")},
            {QStringLiteral("source"), QStringLiteral("atlas-terrain")},
            {QStringLiteral("paint"),
             QJsonObject{{QStringLiteral("raster-opacity"),
                          QJsonArray{QStringLiteral("interpolate"), QJsonArray{QStringLiteral("linear")},
                                     QJsonArray{QStringLiteral("zoom")}, 4.0, hasTerrainTiles ? 0.48 : 0.85,
                                     5.2, hasTerrainTiles ? 0.0 : 0.85}},
                         {QStringLiteral("raster-fade-duration"), 0}}},
        });
    }
    if (hasTerrainTiles) {
        layers.append(QJsonObject{
            {QStringLiteral("id"), QStringLiteral("history-terrain-tiles")},
            {QStringLiteral("type"), QStringLiteral("raster")},
            {QStringLiteral("source"), QStringLiteral("atlas-terrain-tiles")},
            {QStringLiteral("minzoom"), 5.0},
            {QStringLiteral("maxzoom"), 22.0},
            {QStringLiteral("paint"),
             QJsonObject{{QStringLiteral("raster-opacity"),
                          QJsonArray{QStringLiteral("interpolate"), QJsonArray{QStringLiteral("linear")},
                                     QJsonArray{QStringLiteral("zoom")}, 4.2, 0.0, 5.2, 0.48}},
                         {QStringLiteral("raster-fade-duration"), 0}}},
        });
    }

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-world-border")},
        {QStringLiteral("type"), QStringLiteral("line")},
        {QStringLiteral("source"), QStringLiteral("atlas-world")},
        {QStringLiteral("layout"),
         layerOptions(QJsonObject{{QStringLiteral("line-join"), QStringLiteral("round")},
                                  {QStringLiteral("line-cap"), QStringLiteral("round")}},
                      visible(QStringLiteral("history-world-border")))},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("line-color"), QStringLiteral("#9c8463")},
                     {QStringLiteral("line-width"), 0.45},
                     {QStringLiteral("line-opacity"), 0.55}}},
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-paleo-sea")},
        {QStringLiteral("type"), QStringLiteral("fill")},
        {QStringLiteral("source"), QStringLiteral("atlas-hydro-paleo")},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("fill-color"), QStringLiteral("#9fc5ce")},
                     {QStringLiteral("fill-opacity"), 0.35}}},
        {QStringLiteral("layout"), layerOptions(QJsonObject{}, visible(QStringLiteral("history-paleo-sea")))},
    });

    // Interpretive areas are translucent and never enter the administrative snapshot.
    const QJsonArray evidenceTint{"to-color", getProperty("tint")};
    layers.append(QJsonObject{
        {"id", "history-evidence-fill"}, {"type", "fill"}, {"source", "atlas-evidence"},
        {"filter", QJsonArray{"==", QJsonArray{"geometry-type"}, "Polygon"}},
        {"layout", layerOptions({}, visible("history-evidence-fill"))},
        {"paint", QJsonObject{{"fill-color", evidenceTint}, {"fill-opacity", 0.30},
                              {"fill-outline-color", "rgba(0,0,0,0)"}}}
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-hydro-lakes")},
        {QStringLiteral("type"), QStringLiteral("fill")},
        {QStringLiteral("source"), QStringLiteral("atlas-hydro-lakes")},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("fill-color"), QStringLiteral("#a9cbd4")},
                     {QStringLiteral("fill-opacity"), 0.78}}},
        {QStringLiteral("layout"), layerOptions(QJsonObject{}, visible(QStringLiteral("history-hydro-lakes")))},
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-modern-china-highlight")},
        {QStringLiteral("type"), QStringLiteral("fill")},
        {QStringLiteral("source"), QStringLiteral("atlas-modern-province-areas")},
        {QStringLiteral("filter"), QJsonArray{QStringLiteral("!="), getProperty(QStringLiteral("maritime")), true}},
        {QStringLiteral("layout"),
         layerOptions(QJsonObject{}, visible(QStringLiteral("history-modern-china-highlight")))},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("fill-color"), QStringLiteral("#e39a73")},
                     {QStringLiteral("fill-opacity"), 0.16},
                     {QStringLiteral("fill-outline-color"), QStringLiteral("#b23a2a")}}},
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-modern-provinces")},
        {QStringLiteral("type"), QStringLiteral("line")},
        {QStringLiteral("source"), QStringLiteral("atlas-modern-provinces")},
        {QStringLiteral("filter"), QJsonArray{QStringLiteral("!="), getProperty(QStringLiteral("maritime")), true}},
        {QStringLiteral("layout"),
         layerOptions(QJsonObject{{QStringLiteral("line-join"), QStringLiteral("round")},
                                  {QStringLiteral("line-cap"), QStringLiteral("round")}},
                      visible(QStringLiteral("history-modern-provinces")))},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("line-color"), QStringLiteral("#b23a2a")},
                     {QStringLiteral("line-width"), 0.9},
                     {QStringLiteral("line-opacity"), 0.72}}},
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-neighbors-fill")},
        {QStringLiteral("type"), QStringLiteral("fill")},
        {QStringLiteral("source"), QStringLiteral("atlas-neighbors")},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("fill-color"), QStringLiteral("#b7aa90")},
                     {QStringLiteral("fill-opacity"), 0.25}}},
        {QStringLiteral("layout"), layerOptions(QJsonObject{}, visible(QStringLiteral("history-neighbors-fill")))},
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-ghost-border")},
        {QStringLiteral("type"), QStringLiteral("line")},
        {QStringLiteral("source"), QStringLiteral("atlas-ghost")},
        {QStringLiteral("filter"), filterLayer(QStringLiteral("polity"))},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("line-color"), QStringLiteral("#b23a2a")},
                     {QStringLiteral("line-width"), 1.2},
                     {QStringLiteral("line-opacity"), 0.55},
                     {QStringLiteral("line-dasharray"), QJsonArray{4, 3}}}},
        {QStringLiteral("layout"), layerOptions(QJsonObject{}, visible(QStringLiteral("history-ghost-border")))},
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-polity-fill")},
        {QStringLiteral("type"), QStringLiteral("fill")},
        {QStringLiteral("source"), QStringLiteral("atlas")},
        {QStringLiteral("filter"), filterLayer(QStringLiteral("polity"))},
        {QStringLiteral("paint"),
         QJsonObject{
             {QStringLiteral("fill-color"),
              QJsonArray{QStringLiteral("to-color"), getProperty(QStringLiteral("tint"))}},
             {QStringLiteral("fill-opacity"), 0.58},
         }},
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-region-border")},
        {QStringLiteral("type"), QStringLiteral("line")},
        {QStringLiteral("source"), QStringLiteral("atlas")},
        {QStringLiteral("filter"), filterLayer(QStringLiteral("region"))},
        {QStringLiteral("layout"),
         QJsonObject{{QStringLiteral("line-join"), QStringLiteral("round")},
                     {QStringLiteral("line-cap"), QStringLiteral("round")}}},
        {QStringLiteral("paint"),
         QJsonObject{
             {QStringLiteral("line-color"), QStringLiteral("#6d482c")},
             {QStringLiteral("line-width"), 0.8},
             {QStringLiteral("line-opacity"), 0.78},
         }},
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-prefecture-border")},
        {QStringLiteral("type"), QStringLiteral("line")},
        {QStringLiteral("source"), QStringLiteral("atlas")},
        {QStringLiteral("filter"), filterLayer(QStringLiteral("prefecture"))},
        {QStringLiteral("layout"),
         layerOptions(QJsonObject{{QStringLiteral("line-join"), QStringLiteral("round")},
                                  {QStringLiteral("line-cap"), QStringLiteral("round")}},
                      visible(QStringLiteral("history-prefecture-border")))},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("line-color"), QStringLiteral("#806145")},
                     {QStringLiteral("line-width"), 0.45},
                     {QStringLiteral("line-opacity"), 0.36}}},
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-prefecture-fill")},
        {QStringLiteral("type"), QStringLiteral("fill")},
        {QStringLiteral("source"), QStringLiteral("atlas")},
        {QStringLiteral("filter"), filterLayer(QStringLiteral("prefecture"))},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("fill-color"), QStringLiteral("#c2683a")},
                     {QStringLiteral("fill-opacity"), 0.01}}},
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-polity-border")},
        {QStringLiteral("type"), QStringLiteral("line")},
        {QStringLiteral("source"), QStringLiteral("atlas")},
        {QStringLiteral("filter"), filterLayer(QStringLiteral("polity"))},
        {QStringLiteral("layout"),
         QJsonObject{{QStringLiteral("line-join"), QStringLiteral("round")},
                     {QStringLiteral("line-cap"), QStringLiteral("round")}}},
        {QStringLiteral("paint"),
         QJsonObject{
             {QStringLiteral("line-color"), QStringLiteral("#4b2b17")},
             {QStringLiteral("line-width"), 1.15},
             {QStringLiteral("line-opacity"), 0.9},
         }},
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-hydro-rivers")},
        {QStringLiteral("type"), QStringLiteral("line")},
        {QStringLiteral("source"), QStringLiteral("atlas-hydro-rivers")},
        {QStringLiteral("layout"),
         layerOptions(QJsonObject{{QStringLiteral("line-join"), QStringLiteral("round")},
                                  {QStringLiteral("line-cap"), QStringLiteral("round")}},
                      visible(QStringLiteral("history-hydro-rivers")))},
        {QStringLiteral("paint"),
         QJsonObject{
             {QStringLiteral("line-color"), QStringLiteral("#286d8a")},
             {QStringLiteral("line-width"),
              QJsonArray{QStringLiteral("match"), getProperty(QStringLiteral("rank")), 1, 2.7, 2, 1.5,
                         3, 1.0, 0.65}},
             {QStringLiteral("line-opacity"), 0.8},
         }},
    });

    layers.append(QJsonObject{
        {"id", "history-evidence-line"}, {"type", "line"}, {"source", "atlas-evidence"},
        {"layout", layerOptions(QJsonObject{{"line-join", "round"}}, visible("history-evidence-line"))},
        {"paint", QJsonObject{{"line-color", evidenceTint}, {"line-dasharray", QJsonArray{3, 2}},
                              {"line-width", QJsonArray{"case", QJsonArray{"==", QJsonArray{"geometry-type"}, "LineString"}, 3.6, 1.5}},
                              {"line-opacity", 0.92}}}
    });

    const QJsonArray routeColor{QStringLiteral("match"), getProperty(QStringLiteral("_routeGroup")),
                                "wall", "#5a3826", "canal", "#036e68", "road", "#803c77",
                                "silk_land", "#ab5108", "zhidao", "#983928", "sea", "#235789", "#8a4e2a"};
    const auto routeLine = [&](const QString& id, const QString& source, double width, bool casing = false) {
        QJsonObject paint{{"line-width", width}, {"line-color", casing ? QJsonValue("#fffaf0") : QJsonValue(routeColor)}};
        if (!casing) paint.insert("line-dasharray", QJsonArray{4, 2});
        layers.append(QJsonObject{{"id", id}, {"type", "line"}, {"source", source},
                                  {"layout", layerOptions({{"line-join", "round"}, {"line-cap", "round"}}, visible(id))},
                                  {"paint", paint}});
    };
    routeLine("history-corridors", "atlas-corridors", 2.6);
    routeLine("history-corridors-focus-casing", "atlas-corridors-focus", 5.8, true);
    routeLine("history-corridors-focus", "atlas-corridors-focus", 3.2);

    // At overview zoom hundreds of points can obscure the names on a phone.
    // Separate capital paint also avoids a data-driven circle fallback on Vulkan.
    const auto addMarker = [&](const QString& id, const QString& source, const QString& color,
                               double small, double large, const QJsonArray& filter = {}) {
        const auto scale = [](double lo, double hi) {
            return QJsonArray{QStringLiteral("interpolate"), QJsonArray{QStringLiteral("linear")},
                              QJsonArray{QStringLiteral("zoom")}, 1.5, lo, 4.5, hi};
        };
        QJsonObject layer{
            {QStringLiteral("id"), id},
            {QStringLiteral("type"), QStringLiteral("circle")},
            {QStringLiteral("source"), source},
            {QStringLiteral("layout"), layerOptions(QJsonObject{}, visible(id))},
            {QStringLiteral("paint"), QJsonObject{
                {QStringLiteral("circle-radius"), scale(small, large)},
                {QStringLiteral("circle-color"), color},
                {QStringLiteral("circle-stroke-color"), QStringLiteral("#f4e7cf")},
                {QStringLiteral("circle-stroke-width"), scale(0.4, 0.9)},
                {QStringLiteral("circle-opacity"), 0.85},
            }},
        };
        if (!filter.isEmpty()) layer.insert(QStringLiteral("filter"), filter);
        layers.append(layer);
    };
    const auto settlementFilter = [](bool capital) {
        return QJsonArray{capital ? QStringLiteral("==") : QStringLiteral("!="),
                          getProperty(QStringLiteral("capital")), true};
    };
    // Fixed paints keep the affiliation rings usable on both renderers.
    const auto colors = manifest_.value("seatColors").toObject();
    for (auto it = colors.begin(); it != colors.end(); ++it) {
        for (bool capital : {false, true}) {
            const QString id = (capital ? "history-seat-capital-" : "history-seat-town-") + it.key();
            addMarker(id, "atlas-settlements", it.value().toString(), capital ? 5.0 : 3.0, capital ? 9.0 : 6.0,
                      QJsonArray{"all", settlementFilter(capital), QJsonArray{"==", getProperty("affiliation"), it.key()}});
        }
    }
    addMarker(QStringLiteral("history-settlements"), QStringLiteral("atlas-settlements"),
              QStringLiteral("#5b3a1e"), 0.9, 2.2, settlementFilter(false));
    addMarker(QStringLiteral("history-capitals"), QStringLiteral("atlas-settlements"),
              QStringLiteral("#9c2f24"), 1.9, 3.2, settlementFilter(true));
    addMarker(QStringLiteral("history-passes"), QStringLiteral("atlas-passes"),
              QStringLiteral("#7b3d1e"), 1.2, 3.0);
    addMarker(QStringLiteral("history-milestones"), QStringLiteral("atlas-milestones"),
              QStringLiteral("#b23a2a"), 1.5, 3.4);

    const auto addHighlightLayers = [&layers](const QString& source, const QString& prefix) {
        const QJsonArray lineFilter{
            QStringLiteral("match"), QJsonArray{QStringLiteral("geometry-type")},
            QStringLiteral("LineString"), true, QStringLiteral("MultiLineString"), true, false};
        const QJsonArray pointFilter{
            QStringLiteral("match"), QJsonArray{QStringLiteral("geometry-type")},
            QStringLiteral("Point"), true, QStringLiteral("MultiPoint"), true, false};
        layers.append(QJsonObject{
            {QStringLiteral("id"), prefix + QStringLiteral("-fill")},
            {QStringLiteral("type"), QStringLiteral("fill")},
            {QStringLiteral("source"), source},
            {QStringLiteral("filter"), QJsonArray{"match", QJsonArray{"geometry-type"},
                                                   "Polygon", true, "MultiPolygon", true, false}},
            {QStringLiteral("paint"),
             QJsonObject{{QStringLiteral("fill-color"), QStringLiteral("#f4c542")},
                         {QStringLiteral("fill-opacity"), 0.2},
                         {QStringLiteral("fill-outline-color"), QStringLiteral("#d58b1f")}}},
        });
        layers.append(QJsonObject{
            {QStringLiteral("id"), prefix + QStringLiteral("-line")},
            {QStringLiteral("type"), QStringLiteral("line")},
            {QStringLiteral("source"), source},
            {QStringLiteral("filter"), lineFilter},
            {QStringLiteral("layout"),
             QJsonObject{{QStringLiteral("line-join"), QStringLiteral("round")},
                         {QStringLiteral("line-cap"), QStringLiteral("round")}}},
            {QStringLiteral("paint"),
             QJsonObject{{QStringLiteral("line-color"), QStringLiteral("#d58b1f")},
                         {QStringLiteral("line-width"), 2.4},
                         {QStringLiteral("line-opacity"), 0.95}}},
        });
        layers.append(QJsonObject{
            {QStringLiteral("id"), prefix + QStringLiteral("-circle")},
            {QStringLiteral("type"), QStringLiteral("circle")},
            {QStringLiteral("source"), source},
            {QStringLiteral("filter"), pointFilter},
            {QStringLiteral("paint"),
             QJsonObject{{QStringLiteral("circle-radius"), 7.0},
                         {QStringLiteral("circle-color"), QStringLiteral("rgba(244,197,66,0.25)")},
                         {QStringLiteral("circle-stroke-color"), QStringLiteral("#d58b1f")},
                         {QStringLiteral("circle-stroke-width"), 2.0}}},
        });
    };
    addHighlightLayers(QStringLiteral("atlas-highlight"), QStringLiteral("history-highlight"));
    addHighlightLayers(QStringLiteral("atlas-hover-highlight"), QStringLiteral("history-hover-highlight"));

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-person-route")},
        {QStringLiteral("type"), QStringLiteral("line")},
        {QStringLiteral("source"), QStringLiteral("atlas-person-overlay")},
        {QStringLiteral("filter"),
         QJsonArray{QStringLiteral("=="), getProperty(QStringLiteral("kind")), QStringLiteral("route")}},
        {QStringLiteral("layout"),
         QJsonObject{{QStringLiteral("line-join"), QStringLiteral("round")},
                     {QStringLiteral("line-cap"), QStringLiteral("round")}}},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("line-color"),
                      QJsonArray{QStringLiteral("coalesce"), getProperty(QStringLiteral("color")),
                                 QStringLiteral("#8c3a2a")}},
                     {QStringLiteral("line-width"), 2.2},
                     {QStringLiteral("line-opacity"), 0.9},
                     {QStringLiteral("line-dasharray"), QJsonArray{3, 2}}}},
    });
    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-person-stop")},
        {QStringLiteral("type"), QStringLiteral("circle")},
        {QStringLiteral("source"), QStringLiteral("atlas-person-overlay")},
        {QStringLiteral("filter"),
         QJsonArray{QStringLiteral("=="), getProperty(QStringLiteral("kind")), QStringLiteral("stop")}},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("circle-radius"),
                      QJsonArray{QStringLiteral("case"), getProperty(QStringLiteral("active")), 6, 4}},
                     {QStringLiteral("circle-color"),
                      QJsonArray{QStringLiteral("coalesce"), getProperty(QStringLiteral("color")),
                                 QStringLiteral("#8c3a2a")}},
                     {QStringLiteral("circle-stroke-color"), QStringLiteral("#f4ead2")},
                     {QStringLiteral("circle-stroke-width"), 1.4}}},
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-person-shared")},
        {QStringLiteral("type"), QStringLiteral("circle")},
        {QStringLiteral("source"), QStringLiteral("atlas-person-overlay")},
        {QStringLiteral("filter"),
         QJsonArray{QStringLiteral("=="), getProperty(QStringLiteral("kind")), QStringLiteral("shared")}},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("circle-radius"), 7.5},
                     {QStringLiteral("circle-color"), QStringLiteral("#d58b1f")},
                     {QStringLiteral("circle-stroke-color"), QStringLiteral("#fff7e0")},
                     {QStringLiteral("circle-stroke-width"), 2.0}}},
    });
    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-person-shared-route")},
        {QStringLiteral("type"), QStringLiteral("line")},
        {QStringLiteral("source"), QStringLiteral("atlas-person-overlay")},
        {QStringLiteral("filter"),
         QJsonArray{QStringLiteral("=="), getProperty(QStringLiteral("kind")),
                    QStringLiteral("shared-route")}},
        {QStringLiteral("layout"),
         QJsonObject{{QStringLiteral("line-join"), QStringLiteral("round")},
                     {QStringLiteral("line-cap"), QStringLiteral("round")}}},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("line-color"), QStringLiteral("#d58b1f")},
                     {QStringLiteral("line-width"), 1.8},
                     {QStringLiteral("line-opacity"), 0.9},
                     {QStringLiteral("line-dasharray"), QJsonArray{2, 2}}}},
    });
    // Keep the primary stop visible even if a shared marker covers the inner dot.
    layers.append(QJsonObject{
        {"id", "history-person-current"}, {"type", "circle"}, {"source", "atlas-person-overlay"},
        {"filter", QJsonArray{"==", getProperty("current"), true}},
        {"paint", QJsonObject{{"circle-radius", 10}, {"circle-color", "rgba(0,0,0,0)"},
                              {"circle-stroke-width", 2.2}, {"circle-stroke-color", "#422619"}}},
    });
    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-topic-route")},
        {QStringLiteral("type"), QStringLiteral("line")},
        {QStringLiteral("source"), QStringLiteral("atlas-topic-overlay")},
        {QStringLiteral("filter"),
         QJsonArray{QStringLiteral("=="), getProperty(QStringLiteral("kind")), QStringLiteral("route")}},
        {QStringLiteral("layout"),
         QJsonObject{{QStringLiteral("line-join"), QStringLiteral("round")},
                     {QStringLiteral("line-cap"), QStringLiteral("round")}}},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("line-color"), QStringLiteral("#2b5b84")},
                     {QStringLiteral("line-width"), 2.0},
                     {QStringLiteral("line-opacity"), 0.85},
                     {QStringLiteral("line-dasharray"), QJsonArray{2, 2}}}},
    });
    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-topic-stop")},
        {QStringLiteral("type"), QStringLiteral("circle")},
        {QStringLiteral("source"), QStringLiteral("atlas-topic-overlay")},
        {QStringLiteral("filter"),
         QJsonArray{QStringLiteral("=="), getProperty(QStringLiteral("kind")), QStringLiteral("stop")}},
        {QStringLiteral("paint"),
         QJsonObject{{QStringLiteral("circle-radius"), 4.5},
                     {QStringLiteral("circle-color"), QStringLiteral("#2b5b84")},
                     {QStringLiteral("circle-stroke-color"), QStringLiteral("#f4ead2")},
                     {QStringLiteral("circle-stroke-width"), 1.4}}},
    });

    // Draw text above selection and route overlays. Placement runs in reverse,
    // so polity names get first choice of the available space.
    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-hydro-labels")},
        {QStringLiteral("type"), QStringLiteral("symbol")},
        {QStringLiteral("source"), QStringLiteral("atlas-hydro-labels")},
        {QStringLiteral("layout"),
         layerOptions(QJsonObject{{QStringLiteral("text-field"), getProperty(QStringLiteral("label"))},
                                  {QStringLiteral("text-size"), labelSizes_.value(QStringLiteral("history-hydro-labels"))},
                                  {QStringLiteral("text-font"), fontStack(QStringLiteral("history-hydro-labels"))},
                                  {QStringLiteral("symbol-placement"), QStringLiteral("point")}},
                      visible(QStringLiteral("history-hydro-labels")))},
        {QStringLiteral("paint"), labelPaint(QStringLiteral("#32586b"), QStringLiteral("#efe5cf"), 1.2)},
    });

    const QString routeLabels = QStringLiteral("history-corridor-labels");
    layers.append(QJsonObject{
        {"id", routeLabels}, {"type", "symbol"}, {"source", "atlas-corridor-labels"},
        {"layout", layerOptions({{"text-field", getProperty("label")}, {"text-font", fontStack(routeLabels)},
                                 {"text-size", labelSizes_.value(routeLabels)}, {"text-anchor", "bottom"},
                                 {"text-offset", QJsonArray{0, -0.5}}}, visible(routeLabels))},
        {"paint", QJsonObject{{"text-color", routeColor}, {"text-halo-color", "#fff4de"}, {"text-halo-width", 1.4}}},
    });

    const auto pointLabels = [&](const QString& id, const QString& source, const QString& color) {
        layers.append(QJsonObject{
            {"id", id}, {"type", "symbol"}, {"source", source},
            {"filter", QJsonArray{"has", "label"}},
            {"layout", layerOptions({{"text-field", getProperty("label")}, {"text-font", fontStack(id)},
                                     {"text-size", labelSizes_.value(id)}, {"text-anchor", "bottom"},
                                     {"text-offset", QJsonArray{0, -0.8}}}, visible(id))},
            {"paint", labelPaint(color, "#fff4de", 1.5)},
        });
    };
    pointLabels("history-milestone-labels", "atlas-milestones", "#86291c");
    pointLabels("history-person-labels", "atlas-person-overlay", "#392821");

    const auto settlementLabels = [&](const QString& id, bool capital) {
        auto layout = labelLayout(labelSizes_.value(id), fontStack(id));
        if (capital) {
            layout.insert(QStringLiteral("text-variable-anchor"), QJsonArray{"top", "bottom", "left", "right"});
            layout.insert(QStringLiteral("text-radial-offset"), 0.5);
        } else {
            layout.insert(QStringLiteral("text-anchor"), QStringLiteral("top"));
            layout.insert(QStringLiteral("text-offset"), QJsonArray{0, 0.5});
        }
        layers.append(QJsonObject{
            {QStringLiteral("id"), id},
            {QStringLiteral("type"), QStringLiteral("symbol")},
            {QStringLiteral("source"), QStringLiteral("atlas-settlements")},
            {QStringLiteral("filter"), settlementFilter(capital)},
            {QStringLiteral("layout"), layerOptions(layout, visible(id))},
            {QStringLiteral("paint"), labelPaint(capital ? QStringLiteral("#852d1f") : QStringLiteral("#49321f"),
                                                 QStringLiteral("#f3e7d0"), 1.2)},
        });
    };
    settlementLabels(QStringLiteral("history-settlement-labels"), false);

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-pass-labels")},
        {QStringLiteral("type"), QStringLiteral("symbol")},
        {QStringLiteral("source"), QStringLiteral("atlas-passes")},
        {QStringLiteral("layout"),
         layerOptions(QJsonObject{{QStringLiteral("text-field"), getProperty(QStringLiteral("label"))},
                                  {QStringLiteral("text-size"), labelSizes_.value(QStringLiteral("history-pass-labels"))},
                                  {QStringLiteral("text-font"), fontStack(QStringLiteral("history-pass-labels"))},
                                  {QStringLiteral("text-anchor"), QStringLiteral("top")},
                                  {QStringLiteral("text-offset"), QJsonArray{0, 0.5}}},
                      visible(QStringLiteral("history-pass-labels")))},
        {QStringLiteral("paint"), labelPaint(QStringLiteral("#6b3b1e"), QStringLiteral("#f3e7d0"), 1.2)},
    });

    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-region-label")},
        {QStringLiteral("type"), QStringLiteral("symbol")},
        {QStringLiteral("source"), QStringLiteral("atlas-labels")},
        {QStringLiteral("filter"), filterLayer(QStringLiteral("region"))},
        {QStringLiteral("layout"),
         layerOptions(labelLayout(labelSizes_.value(QStringLiteral("history-region-label")),
                                 fontStack(QStringLiteral("history-region-label")), 6),
                      visible(QStringLiteral("history-region-label")))},
        {QStringLiteral("paint"), labelPaint(QStringLiteral("#5a3b22"), QStringLiteral("#f2e7d1"), 1.2)},
    });

    settlementLabels(QStringLiteral("history-capital-labels"), true);

    // Place province names before minor cities in the collision pass.
    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-modern-province-label")},
        {QStringLiteral("type"), QStringLiteral("symbol")},
        {QStringLiteral("source"), QStringLiteral("atlas-modern-province-labels")},
        {QStringLiteral("layout"),
         layerOptions(QJsonObject{{QStringLiteral("text-field"), getProperty(QStringLiteral("label"))},
                                  {QStringLiteral("text-size"), labelSizes_.value(QStringLiteral("history-modern-province-label"))},
                                  {QStringLiteral("text-font"), fontStack(QStringLiteral("history-modern-province-label"))},
                                  {QStringLiteral("text-padding"), 2}},
                      visible(QStringLiteral("history-modern-province-label")))},
        {QStringLiteral("paint"), labelPaint(QStringLiteral("#8c5a3c"), QStringLiteral("#f2e7d1"), 1.4)},
    });

    auto polityLayout = labelLayout(labelSizes_.value(QStringLiteral("history-polity-label")),
                                    fontStack(QStringLiteral("history-polity-label")), 6);
    polityLayout.insert(QStringLiteral("text-letter-spacing"), 0.12);
    layers.append(QJsonObject{
        {QStringLiteral("id"), QStringLiteral("history-polity-label")},
        {QStringLiteral("type"), QStringLiteral("symbol")},
        {QStringLiteral("source"), QStringLiteral("atlas-labels")},
        {QStringLiteral("filter"), filterLayer(QStringLiteral("polity"))},
        {QStringLiteral("layout"),
         layerOptions(polityLayout, visible(QStringLiteral("history-polity-label")))},
        {QStringLiteral("paint"), labelPaint(QStringLiteral("#241406"), QStringLiteral("#fff2d6"), 1.6)},
    });

    QJsonObject style{
        {QStringLiteral("version"), 8},
        {QStringLiteral("name"), QStringLiteral("HistoryView local snapshot")},
        {QStringLiteral("projection"), QJsonObject{{QStringLiteral("name"), QStringLiteral("globe")}}},
        {QStringLiteral("sources"), sources},
        {QStringLiteral("layers"), layers},
    };
    const QString next = QString::fromUtf8(QJsonDocument(style).toJson(QJsonDocument::Compact));
    if (next != styleJson_) {
        styleJson_ = next;
        emit styleJsonChanged();
    }
}

bool AtlasController::load(const QString& dataDir, int year, const QSize& viewportSize, QString* error) {
    if (sourceTimer_) sourceTimer_->stop();
    pendingSources_.clear();
    snapshotCache_.clear();
    yearSources_.clear();
    dataDir_ = dataDir;
    styleJson_.clear();
    const QSize viewport = viewportSize.isEmpty() ? QSize(1280, 800) : viewportSize;
    setViewportSize(viewport.width(), viewport.height());
    error_.clear();
    activeMilestone_.clear();
    activeMilestoneIndex_ = -1;
    placeTraceActive_ = false;
    placeTrace_.clear();
    corridorFocus_.clear();
    corridorFocusBounds_.clear();
    forcedMilestoneIndex_ = -1;
    dismissedMilestoneYear_ = 0;
    dismissedMilestoneIndex_ = -1;
    milestoneDismissed_ = false;
    QJsonDocument manifestDocument;
    QJsonDocument dynastiesDocument;
    if (!readJson(dataDir_ + QStringLiteral("/manifest.json"), &manifestDocument)) return fail(error_, error);
    const QJsonObject localOnly = manifestDocument.object().value(QStringLiteral("localOnly")).toObject();
    const bool hasChgis = localOnly.value(QStringLiteral("chgisPrefectures")).toBool();
    const bool hasTerrainAsset =
        !localOnly.value(QStringLiteral("terrainRelief")).toString().isEmpty() &&
        QFileInfo::exists(QDir(dataDir_).absoluteFilePath(QStringLiteral("assets/terrain_relief.webp")));
    manifest_ = manifestDocument.object();
    attribution_ = manifest_.value(QStringLiteral("attribution")).toString().trimmed();
    if (hasChgis || (attribution_.isEmpty() && manifest_.value("upstream").toObject().value("repo").toString()
            .contains("jiangshan-map"))) {
        attribution_ = QStringLiteral(
                       "数据：江山时序 Jiangshan Atlas · GPL-3.0 · %1 · 现代省界：DataV GeoAtlas · %2 · 历史边界为示意性近似")
                       .arg(hasChgis ? QStringLiteral("郡州府层：CHGIS/Hartwell（仅本机学术非商业，不得再分发）")
                                     : QStringLiteral("郡州府层未包含"),
                            hasTerrainAsset ? QStringLiteral("地形：本地晕渲（SRTM/GMTED）")
                                            : QStringLiteral("地形未包含"));
    } else if (attribution_.isEmpty()) {
        attribution_ = QStringLiteral("外部数据 · 来源及使用条件见数据包说明");
    }
    if (!readJson(dataDir_ + QStringLiteral("/dynasties.json"), &dynastiesDocument)) return fail(error_, error);
    if (!dynastiesDocument.isArray()) return fail(QStringLiteral("dynasties.json is not an array"), error);
    dynasties_ = dynastiesDocument.array();
    if (dynasties_.isEmpty()) return fail(QStringLiteral("dynasties.json is empty"), error);
    worldCountries_ = emptyCollection();
    QFile worldFile(QDir(dataDir_).filePath(QStringLiteral("layers/world_countries.geojson")));
    if (worldFile.open(QIODevice::ReadOnly)) {
        const QJsonDocument worldDocument = QJsonDocument::fromJson(worldFile.readAll());
        if (worldDocument.isObject()) {
            worldCountries_ = worldDocument.object();
            QJsonArray kept;
            for (const QJsonValue& value : worldCountries_.value(QStringLiteral("features")).toArray()) {
                const QJsonObject feature = value.toObject();
                if (feature.value(QStringLiteral("properties")).toObject().value(QStringLiteral("name")).toString() ==
                    QStringLiteral("Antarctica"))
                    continue;
                kept.append(feature);
            }
            worldCountries_.insert(QStringLiteral("features"), kept);
        }
    }
    const QJsonArray coverageYears =
        manifest_.value(QStringLiteral("coverage")).toObject().value(QStringLiteral("years")).toArray();
    if (coverageYears.size() == 2) {
        minYear_ = coverageYears.at(0).toInt();
        maxYear_ = coverageYears.at(1).toInt();
    } else {
        minYear_ = dynasties_.first().toObject().value(QStringLiteral("fromYear")).toInt();
        maxYear_ = dynasties_.last().toObject().value(QStringLiteral("toYear")).toInt();
    }

    evidence_ = emptyCollection();
    if (QFileInfo::exists(dataDir_ + "/layers/evidence.geojson") && !readLayer("evidence", &evidence_))
        return fail(error_, error);
    if (!readLayer(QStringLiteral("corridors"), &corridors_) ||
        !readLayer(QStringLiteral("settlements"), &settlements_) ||
        !readLayer(QStringLiteral("milestones"), &milestones_) ||
        !readLayer(QStringLiteral("neighbors"), &neighbors_) ||
        !readLayer(QStringLiteral("hydro_rivers"), &hydroRivers_) ||
        !readLayer(QStringLiteral("hydro_lakes"), &hydroLakes_) ||
        !readLayer(QStringLiteral("hydro_paleo_sea"), &hydroPaleo_) ||
        !readLayer(QStringLiteral("hydro_labels"), &hydroLabels_) ||
        !readLayer(QStringLiteral("passes"), &passes_) ||
        !readLayer(QStringLiteral("modern_provinces"), &modernProvinces_) ||
        !readLayer(QStringLiteral("modern_province_areas"), &modernProvinceAreas_) ||
        !readLayer(QStringLiteral("modern_province_labels"), &modernProvinceLabels_)) {
        return fail(error_, error);
    }

    // Keep the separately licensed reference database independent on disk.
    if (QFileInfo::exists(dataDir_ + "/layers/modern_settlements.geojson")) {
        QJsonObject modern;
        if (!readLayer("modern_settlements", &modern)) return fail(error_, error);
        if (!modern.value("features").isArray()) return fail(QStringLiteral("Missing modern city features"), error);
        auto towns = settlements_.value("features").toArray();
        for (const auto& value : modern.value("features").toArray()) {
            const auto feature = value.toObject();
            const auto p = feature.value("properties").toObject();
            if (p.value("dynasty") != "prc" || !p.value("modernReference").toBool() ||
                feature.value("geometry").toObject().value("type") != "Point" ||
                feature.value("geometry").toObject().value("coordinates").toArray().size() != 2)
                return fail(QStringLiteral("Invalid modern city reference"), error);
            towns.append(feature);
        }
        settlements_.insert("features", towns);
    }

    QJsonDocument contentDocument;
    if (!readJson(dataDir_ + QStringLiteral("/content/era_spans.json"), &contentDocument))
        return fail(error_, error);
    eraSpans_ = contentDocument.array();
    if (!readJson(dataDir_ + QStringLiteral("/content/era_pinyin.json"), &contentDocument))
        return fail(error_, error);
    eraPinyin_ = contentDocument.array();
    if (!readJson(dataDir_ + QStringLiteral("/content/polity_profiles.json"), &contentDocument))
        return fail(error_, error);
    polityProfiles_ = contentDocument.array();
    if (!readJson(dataDir_ + QStringLiteral("/content/person_profiles.json"), &contentDocument))
        return fail(error_, error);
    personProfiles_ = contentDocument.array();
    if (!readJson(dataDir_ + QStringLiteral("/content/milestone_sources.json"), &contentDocument))
        return fail(error_, error);
    milestoneSources_ = contentDocument.object();
    if (!readJson(dataDir_ + QStringLiteral("/content/pass_details.json"), &contentDocument))
        return fail(error_, error);
    passDetails_ = contentDocument.object();
    if (!readJson(dataDir_ + QStringLiteral("/content/place_landmark_events.json"), &contentDocument))
        return fail(error_, error);
    placeEvents_ = contentDocument.array();
    if (!readJson(dataDir_ + QStringLiteral("/content/historical_journeys.json"), &contentDocument))
        return fail(error_, error);
    journeys_ = contentDocument.array();
    if (!readJson(dataDir_ + QStringLiteral("/content/featured_topics.json"), &contentDocument))
        return fail(error_, error);
    topics_ = contentDocument.array();
    if (!readJson(dataDir_ + QStringLiteral("/content/place_gazetteer.json"), &contentDocument))
        return fail(error_, error);
    placeGazetteer_ = contentDocument.array();
    if (!readJson(dataDir_ + QStringLiteral("/content/city_lore.json"), &contentDocument))
        return fail(error_, error);
    cityLore_ = contentDocument.array();
    if (!readJson(dataDir_ + QStringLiteral("/content/en_locale.json"), &contentDocument))
        return fail(error_, error);
    enLocale_ = contentDocument.object();
    if (!readJson(dataDir_ + QStringLiteral("/content/name_pinyin.json"), &contentDocument))
        return fail(error_, error);
    namePinyin_ = contentDocument.object();
    guqinTracks_.clear();
    guqinAvailable_ = false;
    const QString guqinPath = dataDir_ + QStringLiteral("/content/guqin_tracks.json");
    if (QFileInfo::exists(guqinPath)) {
        if (!readJson(guqinPath, &contentDocument)) return fail(error_, error);
        for (const QJsonValue& value : contentDocument.array()) {
            QJsonObject track = value.toObject();
            const QString file = track.value(QStringLiteral("file")).toString();
            if (file.isEmpty()) continue;
            const QString audioPath =
                QDir(dataDir_).absoluteFilePath(QStringLiteral("assets/audio/") + file);
            if (QFileInfo::exists(audioPath)) {
                track.insert(QStringLiteral("url"),
                             QUrl::fromLocalFile(audioPath).toString(QUrl::FullyEncoded));
                guqinAvailable_ = true;
            }
            guqinTracks_.append(track.toVariantMap());
        }
    }

    layerVisibility_.clear();
    layerVisibility_.insert(QStringLiteral("history-modern-province-label"), false);
    layerVisibility_.insert(QStringLiteral("history-modern-china-highlight"), false);
    layerVisibility_.insert(QStringLiteral("history-neighbors-fill"), false);

    int requested = std::clamp(year, minYear_, maxYear_);
    if (requested == 0) requested = (year < 0) ? -1 : 1;
    QJsonObject dynasty;
    QJsonObject phase;
    QString snapKey;
    if (!resolveYear(requested, &dynasty, &phase, &snapKey)) return fail(error_, error);
    QJsonObject snapshot;
    if (!loadSnapshot(snapKey, &snapshot)) return fail(error_, error);

    year_ = requested;
    dynastyKey_ = dynasty.value(QStringLiteral("key")).toString();
    applyEraLayerVisibility();
    dynastyTitle_ = dynasty.value(QStringLiteral("title")).toString();
    dynastySummary_ = dynasty.value(QStringLiteral("summary")).toString();
    dynastySeat_ = dynasty.value(QStringLiteral("seat")).toString();
    phaseOverview_ = phase.value(QStringLiteral("overview")).toString();
    const QJsonObject englishDynasty =
        enLocale_.value(QStringLiteral("dynasties"))
            .toObject()
            .value(dynasty.value(QStringLiteral("key")).toString())
            .toObject();
    dynastyTitleEn_ = englishDynasty.value(QStringLiteral("name")).toString();
    dynastySummaryEn_ = englishDynasty.value(QStringLiteral("desc")).toString();
    snapshotKey_ = snapKey;
    snapshot_ = snapshot;
    snapshotBytes_ = snapshotCache_.object(snapKey)->bytes;
    previousSnapshot_ = emptyCollection();
    previousSnapshotKey_.clear();

    double west = 73.0, south = 18.0, east = 135.0, north = 53.0;
    const QJsonArray bbox = snapshot.value(QStringLiteral("bbox")).toArray();
    if (bbox.size() == 4) {
        west = bbox.at(0).toDouble(west);
        south = bbox.at(1).toDouble(south);
        east = bbox.at(2).toDouble(east);
        north = bbox.at(3).toDouble(north);
    }
    const double lonSpan = std::max(0.01, east - west);
    const double mercSpan = std::max(0.001, mercatorY(north) - mercatorY(south));
    centerLongitude_ = (west + east) * 0.5;
    centerLatitude_ = inverseMercatorY((mercatorY(north) + mercatorY(south)) * 0.5);
    const double width = std::max(320.0, viewportSize.width() * 0.88);
    const double height = std::max(240.0, viewportSize.height() * 0.82);
    const double zoomLon = std::log2(width * 360.0 / (lonSpan * kTileSize));
    const double zoomLat = std::log2(height * 2.0 * kPi / (mercSpan * kTileSize));
    zoom_ = std::clamp(std::min(zoomLon, zoomLat), 1.0, 20.0);

    buildTimeline();
    updateEraLabel();
    rebuildChronicleEvents();
    rebuildLegend();
    rebuildTopicList();
    updateFonts();
    buildStyleJson();
    return true;
}

void AtlasController::setYear(int year) {
    stopPersonPlayback();
    stopPlayback();
    applyYear(year);
}

void AtlasController::submitYearSource(const QString& id, const QVariantMap& params) {
    // Keep the territory and its labels together. Stagger secondary tile rebuilds
    // during event flights, replacing queued data by source on repeated clicks.
    if (!sourceTimer_) {
        sourceTimer_ = new QTimer(this);
        sourceTimer_->setInterval(20);
        connect(sourceTimer_, &QTimer::timeout, this, [this] {
            if (!pendingSources_.isEmpty()) {
                const auto entry = pendingSources_.takeFirst();
                emit sourceUpdated(entry.first, entry.second);
            }
            if (pendingSources_.isEmpty()) sourceTimer_->stop();
        });
    }
    for (auto& entry : pendingSources_) {
        if (entry.first == id) {
            entry.second = params;
            return;
        }
    }
    pendingSources_.append(qMakePair(id, params));
    if (!sourceTimer_->isActive()) sourceTimer_->start();
}

bool AtlasController::applyYear(int year, bool flight) {
    int requested = std::clamp(year, minYear_, maxYear_);
    if (requested == 0) requested = (year_ < 0) ? 1 : -1;
    if (requested == year_) return true;
    if (!flight) {
        if (sourceTimer_) sourceTimer_->stop();
        while (!pendingSources_.isEmpty()) {
            const auto entry = pendingSources_.takeFirst();
            emit sourceUpdated(entry.first, entry.second);
        }
    }
    forcedMilestoneIndex_ = -1;
    if (dismissedMilestoneYear_ != requested) {
        dismissedMilestoneYear_ = 0;
        dismissedMilestoneIndex_ = -1;
        milestoneDismissed_ = false;
    }

    QJsonObject dynasty;
    QJsonObject phase;
    QString snapKey;
    if (!resolveYear(requested, &dynasty, &phase, &snapKey)) {
        qWarning().noquote() << error_;
        error_.clear();
        return false;
    }
    QJsonObject snapshot;
    if (!loadSnapshot(snapKey, &snapshot)) {
        qWarning().noquote() << error_;
        error_.clear();
        return false;
    }

    const bool wasModern = dynastyKey_ == "prc";
    const bool dynastyChanged = dynastyKey_ != dynasty.value(QStringLiteral("key")).toString();
    const bool snapshotChanged = snapKey != snapshotKey_;
    const QJsonObject oldSnapshot = snapshot_;
    const QString oldSnapshotKey = snapshotKey_;

    year_ = requested;
    dynastyKey_ = dynasty.value(QStringLiteral("key")).toString();
    applyEraLayerVisibility(wasModern != (dynastyKey_ == "prc"));
    dynastyTitle_ = dynasty.value(QStringLiteral("title")).toString();
    dynastySummary_ = dynasty.value(QStringLiteral("summary")).toString();
    dynastySeat_ = dynasty.value(QStringLiteral("seat")).toString();
    phaseOverview_ = phase.value(QStringLiteral("overview")).toString();
    const QJsonObject englishDynasty =
        enLocale_.value(QStringLiteral("dynasties"))
            .toObject()
            .value(dynasty.value(QStringLiteral("key")).toString())
            .toObject();
    dynastyTitleEn_ = englishDynasty.value(QStringLiteral("name")).toString();
    dynastySummaryEn_ = englishDynasty.value(QStringLiteral("desc")).toString();
    snapshotKey_ = snapKey;
    updateEraLabel();

    if (dynastyChanged) updateFonts();
    if (snapshotChanged) {
        // An event-only period must not inherit borders from the last historical view.
        const bool blankPhase = snapshot.value(QStringLiteral("features")).toArray().isEmpty();
        previousSnapshot_ = blankPhase ? emptyCollection() : oldSnapshot;
        previousSnapshotKey_ = blankPhase ? QString() : oldSnapshotKey;
        snapshot_ = snapshot;
        // Reuse the original files rather than serializing both polygon sets on the GUI thread.
        const auto polygons = [](const QByteArray& bytes) {
            return QVariantMap{{QStringLiteral("type"), QStringLiteral("geojson")},
                               {QStringLiteral("data"), bytes}, {QStringLiteral("asyncGeoJSON"), true}};
        };
        const auto oldBytes = snapshotBytes_;
        snapshotBytes_ = snapshotCache_.object(snapKey)->bytes;
        const auto ghost = polygons(blankPhase ? snapshotBytes_ : oldBytes);
        emit sourceUpdated(QStringLiteral("atlas"), polygons(snapshotBytes_));
        emit sourceUpdated(QStringLiteral("atlas-labels"), sourceParams(labelData()));
        if (flight) submitYearSource(QStringLiteral("atlas-ghost"), ghost);
        else emit sourceUpdated(QStringLiteral("atlas-ghost"), ghost);
    }

    bool focusChanged = false;
    if (!corridorFocus_.isEmpty()) {
        const auto bounds = corridorBounds(corridorFocus_);
        focusChanged = bounds != corridorFocusBounds_;
        corridorFocusBounds_ = bounds;
        if (bounds.isEmpty()) corridorFocus_.clear();
    }
    const auto update = [this, flight](const QString& id, const QJsonObject& data) {
        if (yearSources_.value(id) == data) return;
        yearSources_.insert(id, data);
        auto params = sourceParams(data);
        if (params.value(QStringLiteral("data")).toByteArray().size() > 8192)
            params.insert(QStringLiteral("asyncGeoJSON"), true);
        if (flight && !id.startsWith(QStringLiteral("atlas-corridor"))) submitYearSource(id, params);
        else emit sourceUpdated(id, params);
    };
    const auto routes = corridorsForYear(year_);
    update("atlas-evidence", indexedForYear(evidence_, "evidence", year_));
    update("atlas-corridors", routes);
    update("atlas-corridor-labels", corridorLabels(routes));
    update("atlas-corridors-focus", corridorFocus_.isEmpty() ? emptyCollection() : routes);
    update(QStringLiteral("atlas-settlements"), indexedForYear(settlements_, QStringLiteral("settlement"), year_));
    update(QStringLiteral("atlas-milestones"), milestonesForYear(year_));
    update(QStringLiteral("atlas-hydro-rivers"), indexedForYear(hydroRivers_, QStringLiteral("river"), year_));
    update(QStringLiteral("atlas-hydro-lakes"), indexedForYear(hydroLakes_, QStringLiteral("lake"), year_));
    update(QStringLiteral("atlas-hydro-paleo"), hydroForYear(hydroPaleo_, year_));
    update(QStringLiteral("atlas-hydro-labels"), hydroForYear(hydroLabels_, year_));
    update(QStringLiteral("atlas-passes"), indexedForYear(passes_, QStringLiteral("pass"), year_));
    if (dynastyChanged) rebuildChronicleEvents();
    else refreshActiveMilestone();
    rebuildLegend();
    if (focusChanged) emit corridorFocusChanged();
    if (!selection_.isEmpty()) {
        selection_.clear();
        rebuildSelectionBounds();
        emit selectionChanged();
        emit sourceUpdated(QStringLiteral("atlas-highlight"), sourceParams(emptyCollection()));
    }
    if (!hoverInfo_.isEmpty()) {
        hoverInfo_.clear();
        emit hoverInfoChanged();
        emit sourceUpdated(QStringLiteral("atlas-hover-highlight"), sourceParams(emptyCollection()));
    }
    if (personActive_ && personRangeStart() == personRangeEnd() && personRangeStart() != 0 && year_ != personRangeStart())
        closePerson();
    if (personActive_) {
        if (!comparePeople_.isEmpty()) refreshPersonCompare();
        updatePersonOverlay();
        emit personChanged();
    }
    emit yearChanged();
    return true;
}

void AtlasController::stepYear(int delta) {
    setYear(year_ + delta);
}

void AtlasController::setLayerVisible(const QString& layer, bool visible) {
    const bool old = layerVisibility_.value(layer, true);
    if (old == visible) return;
    layerVisibility_.insert(layer, visible);
    emit layerVisibilityChanged(layer, visible);
    if (layer == "history-evidence-fill") rebuildLegend();
    if (layer == QStringLiteral("history-milestones")) {
        const bool nextTerritoryOnly = !visible;
        if (territoryOnly_ != nextTerritoryOnly) {
            territoryOnly_ = nextTerritoryOnly;
            emit territoryOnlyChanged();
        }
    }
}

void AtlasController::applyEraLayerVisibility(bool resetReferences) {
    const bool modernEra = dynastyKey_ == QStringLiteral("prc");
    // Preserve manual overrides until the next transition between historical and modern views.
    if (resetReferences) {
        setLayerVisible(QStringLiteral("history-modern-provinces"), modernEra);
        setLayerVisible(QStringLiteral("history-modern-province-label"), modernEra);
    }
    setLayerVisible(QStringLiteral("history-modern-china-highlight"), modernEra);
    const bool showPlaces = !modernEra && layerVisibility_.value(QStringLiteral("history-settlements"), true);
    setLayerVisible(QStringLiteral("history-hydro-labels"),
                    !modernEra && layerVisibility_.value(QStringLiteral("history-hydro-rivers"), true));
    setLayerVisible(QStringLiteral("history-passes"), showPlaces);
    setLayerVisible(QStringLiteral("history-pass-labels"), showPlaces);
}

void AtlasController::setLayerGroupVisible(const QString& group, bool visible) {
    QStringList layers;
    if (group == QStringLiteral("hydro")) {
        layers = {QStringLiteral("history-paleo-sea"), QStringLiteral("history-hydro-lakes"),
                  QStringLiteral("history-hydro-rivers"), QStringLiteral("history-hydro-labels")};
    } else if (group == "evidence") {
        layers = {"history-evidence-fill", "history-evidence-line"};
        if (!visible) {
            if (selection_.value("properties").toMap().value("layer") == "evidence") clearSelection();
            if (hoverInfo_.value("properties").toMap().value("layer") == "evidence") clearHover();
        }
    } else if (group == QStringLiteral("terrain")) {
        if (hasTerrain_) layers.append(QStringLiteral("history-terrain"));
        if (hasTerrainTiles_) layers.append(QStringLiteral("history-terrain-tiles"));
    } else if (group == QStringLiteral("modernProvinces")) {
        layers = {QStringLiteral("history-modern-provinces")};
    } else if (group == QStringLiteral("modernProvinceNames")) {
        layers = {QStringLiteral("history-modern-province-label")};
    } else if (group == QStringLiteral("settlements")) {
        layers = {QStringLiteral("history-settlements"), QStringLiteral("history-capitals"),
                  QStringLiteral("history-settlement-labels"),
                  QStringLiteral("history-capital-labels"), QStringLiteral("history-passes"),
                  QStringLiteral("history-pass-labels")};
        layers.append(affiliationLayers());
    } else if (group == QStringLiteral("milestones")) {
        layers = {QStringLiteral("history-milestones"), QStringLiteral("history-milestone-labels")};
    } else if (group == QStringLiteral("corridors")) {
        layers = {QStringLiteral("history-corridors"), QStringLiteral("history-corridors-focus-casing"),
                  QStringLiteral("history-corridors-focus"), QStringLiteral("history-corridor-labels")};
    } else if (group == QStringLiteral("ghost")) {
        layers = {QStringLiteral("history-ghost-border")};
    } else if (group == QStringLiteral("neighbors")) {
        layers = {QStringLiteral("history-neighbors-fill")};
    } else if (group == QStringLiteral("regions")) {
        layers = {QStringLiteral("history-prefecture-fill"), QStringLiteral("history-prefecture-border"),
                  QStringLiteral("history-region-border"), QStringLiteral("history-region-label")};
    } else if (group == QStringLiteral("polities")) {
        layers = {QStringLiteral("history-polity-fill"), QStringLiteral("history-polity-border"),
                  QStringLiteral("history-polity-label")};
    }
    for (const QString& layer : layers) {
        const bool historical = layer == "history-passes" || layer == "history-pass-labels" || layer == "history-hydro-labels";
        setLayerVisible(layer, visible && !(historical && dynastyKey_ == "prc"));
    }
    if (group == "settlements" && personActive_) updatePersonOverlay();
}

void AtlasController::buildTimeline() {
    timelineBands_.clear();
    QHash<QString, QSet<int>> eventYearsByDynasty;
    for (const QJsonValue& value : milestones_.value(QStringLiteral("features")).toArray()) {
        const QJsonObject p = value.toObject().value(QStringLiteral("properties")).toObject();
        const QString dynasty = p.value(QStringLiteral("dynasty")).toString();
        const QJsonValue yearValue = p.value(QStringLiteral("year"));
        if (!dynasty.isEmpty() && yearValue.isDouble())
            eventYearsByDynasty[dynasty].insert(yearValue.toInt());
    }

    for (const QJsonValue& value : dynasties_) {
        const QJsonObject dynasty = value.toObject();
        const int rawFrom = dynasty.value(QStringLiteral("fromYear")).toInt();
        const int rawTo = dynasty.value(QStringLiteral("toYear")).toInt();
        const int from = std::max(rawFrom, minYear_);
        const int to = std::min(rawTo, maxYear_);
        if (from > to) continue;
        const QString key = dynasty.value(QStringLiteral("key")).toString();
        QVariantList phaseYears;
        for (const QJsonValue& phaseValue : dynasty.value(QStringLiteral("phases")).toArray()) {
            const int until = phaseValue.toObject().value(QStringLiteral("until")).toInt();
            if (until > from && until < to) phaseYears.append(until);
        }
        QVariantList eventYears;
        QList<int> sortedEvents = eventYearsByDynasty.value(key).values();
        std::sort(sortedEvents.begin(), sortedEvents.end());
        for (int y : sortedEvents) {
            if (y >= from && y <= to) eventYears.append(y);
        }
        timelineBands_.append(QVariantMap{
            {QStringLiteral("key"), key},
            {QStringLiteral("title"), dynasty.value(QStringLiteral("title")).toString()},
            {QStringLiteral("tint"), dynasty.value(QStringLiteral("tint")).toString()},
            {QStringLiteral("fromYear"), from},
            {QStringLiteral("toYear"), to},
            {QStringLiteral("focusYear"), dynasty.value(QStringLiteral("focusYear")).toInt()},
            {QStringLiteral("weight"), std::max(to - from, 60)},
            {QStringLiteral("phaseYears"), phaseYears},
            {QStringLiteral("eventYears"), eventYears},
        });
    }
}

void AtlasController::updateEraLabel() {
    eraLabel_ = eraLabelForYear(year_, false);
    eraLabelEn_ = eraLabelForYear(year_, true);
}

QString AtlasController::eraLabelForYear(int year, bool english) const {
    if (eraSpans_.isEmpty()) return {};
    // The imperial/republican era table has no PRC reign eras. The last
    // Republican span is open-ended, so stop it at the PRC founding instead
    // of showing an impossible "Republic of China year 114" for 2026.
    if (year >= 1949) return {};
    int bestIndex = -1;
    int bestStart = std::numeric_limits<int>::min();
    for (int i = 0; i < eraSpans_.size(); ++i) {
        const QJsonArray span = eraSpans_.at(i).toArray();
        if (span.size() < 4) continue;
        const int start = span.at(0).toInt();
        if (start <= year && start >= bestStart) {
            bestStart = start;
            bestIndex = i;
        }
    }
    if (bestIndex < 0) return {};
    const QJsonArray span = eraSpans_.at(bestIndex).toArray();
    if (english) return span.at(4).toString();
    const QString eraName = span.at(1).toString();
    if (eraName.isEmpty()) return {};
    const int startInEra = span.at(2).toInt(1);
    const int yearInEra = startInEra + (year - span.at(0).toInt());
    return eraName + chineseYearNumber(yearInEra) + QStringLiteral("年");
}

// A year can contain several battles. Translations on each record disambiguate them.
QPair<QString, QString> AtlasController::eventEnglish(const QJsonObject& p) const {
    const auto key = p.value("dynasty").toString() + ':' + QString::number(p.value("year").toInt());
    const auto fallback = enLocale_.value("milestones").toObject().value(key).toArray();
    auto headline = p.value("headline_en").toString();
    auto site = p.value("site_en").toString();
    if (headline.isEmpty() && !fallback.isEmpty()) headline = fallback.at(0).toString();
    if (site.isEmpty() && fallback.size() > 1) site = fallback.at(1).toString();
    return {headline, site};
}

QVariantList AtlasController::journeyLinks(const QJsonArray& keys) const {
    QVariantList links;
    for (const auto& key : keys) {
        if (!key.isString() || !std::any_of(journeys_.cbegin(), journeys_.cend(), [&](const QJsonValue& item) {
                const auto journey = item.toObject();
                return journey.value("key") == key && !journey.value("stops").toArray().isEmpty();
            })) continue;
        for (const auto& value : personProfiles_) {
            const auto profile = value.toObject();
            if (profile.value("journeyKey") != key) continue;
            links.append(QVariantMap{{"key", key.toString()}, {"zh", profile.value("zh").toString()},
                                     {"en", profile.value("en").toString()}});
            break;
        }
    }
    return links;
}

// Battles sometimes share a marker with a town. Only link an explicit ID and dated
// segment, since names and coordinates can repeat across different settlements.
QVariantList AtlasController::relatedRecords(const QVariantMap& properties) const {
    const bool battle = properties.value("layer") == "battle";
    if (!battle && !properties.contains("ancient")) return {};
    const int seatId = properties.value(battle ? "relatedSeatId" : "seatId").toInt();
    if (seatId <= 0) return {};
    const auto group = battle ? QStringLiteral("settlement") : QStringLiteral("milestone");
    const auto targets = (battle ? settlements_ : milestones_).value("features").toArray();
    QVariantList links;
    for (int i = 0; i < targets.size(); ++i) {
        const auto p = targets.at(i).toObject().value("properties").toObject();
        if (p.value(battle ? "seatId" : "relatedSeatId").toInt() != seatId) continue;
        if (!battle && (p.value("layer") != "battle" || p.value("relatedSeatYear").toInt() != year_)) continue;
        const int year = battle ? properties.value("relatedSeatYear").toInt() : p.value("year").toInt();
        if (!year || year < minYear_ || year > maxYear_ || mapRecord(group, i, year).isEmpty()) continue;
        const auto title = p.value(battle ? "ancient" : "headline").toString();
        if (title.isEmpty()) continue;
        const auto en = battle ? p.value("ancient_en").toString() : eventEnglish(p).first;
        links.append(QVariantMap{{"mapGroup", group}, {"mapIndex", i}, {"year", year},
                                 {"title", title}, {"titleEn", en}});
    }
    if (battle && links.size() > 1) return {};
    return links;
}

void AtlasController::rebuildChronicleEvents() {
    QVector<QVariantMap> events;
    const auto features = milestones_.value("features").toArray();
    for (int i = 0; i < features.size(); ++i) {
        const auto feature = features.at(i).toObject();
        const QJsonObject p = feature.value(QStringLiteral("properties")).toObject();
        if (p.value(QStringLiteral("dynasty")).toString() != dynastyKey_) continue;
        const int eventYear = p.value(QStringLiteral("year")).toInt();
        QStringList sourceParts;
        const QJsonArray sourceGroups =
            milestoneSources_.value(dynastyKey_ + QStringLiteral(":") + QString::number(eventYear)).toArray();
        for (const QJsonValue& groupValue : sourceGroups) {
            const QJsonArray group = groupValue.toArray();
            if (group.isEmpty()) continue;
            QStringList volumes;
            for (const QJsonValue& volume : group.at(1).toArray()) volumes << volume.toString();
            QString part = QStringLiteral("《%1》").arg(group.at(0).toString());
            if (!volumes.isEmpty()) part += volumes.join(QStringLiteral("、"));
            sourceParts << part;
        }
        const auto [headlineEn, siteEn] = eventEnglish(p);
        const QString eventSource = p.value(QStringLiteral("source")).toString();
        events.append(QVariantMap{
            {QStringLiteral("year"), eventYear},
            {"mapIndex", i},
            {"battle", p.value("layer") == "battle"},
            {"detail", p.value("detail").toString()},
            {"detailEn", p.value("detail_en").toString()},
            {"journeys", journeyLinks(p.value("journeys").toArray())},
            {"relatedRecords", relatedRecords(p.toVariantMap())},
            {QStringLiteral("headline"), p.value(QStringLiteral("headline")).toString()},
            {QStringLiteral("site"), p.value(QStringLiteral("site")).toString()},
            {QStringLiteral("source"),
             eventSource.isEmpty() ? sourceParts.join(QStringLiteral("；")) : eventSource},
            {QStringLiteral("headlineEn"), headlineEn},
            {QStringLiteral("siteEn"), siteEn},
            {QStringLiteral("eraLabel"), eraLabelForYear(eventYear, false)},
            {QStringLiteral("eraLabelEn"), eraLabelForYear(eventYear, true)},
            {QStringLiteral("coord"),
             feature.value(QStringLiteral("geometry")).toObject().value(QStringLiteral("coordinates")).toArray()
                 .toVariantList()},
        });
    }
    std::stable_sort(events.begin(), events.end(), [](const QVariantMap& a, const QVariantMap& b) {
        return a.value(QStringLiteral("year")).toInt() < b.value(QStringLiteral("year")).toInt();
    });
    chronicleEvents_.clear();
    for (const QVariantMap& event : events) chronicleEvents_.append(event);
    emit chronicleEventsChanged();
    refreshActiveMilestone();
}

void AtlasController::refreshActiveMilestone() {
    int chosen = -1;
    if (!chronicleEvents_.isEmpty()) {
        if (forcedMilestoneIndex_ >= 0 && forcedMilestoneIndex_ < chronicleEvents_.size()) {
            const int forcedYear =
                chronicleEvents_.at(forcedMilestoneIndex_).toMap().value(QStringLiteral("year")).toInt();
            if (forcedYear == year_)
                chosen = forcedMilestoneIndex_;
            else
                forcedMilestoneIndex_ = -1;
        }
        if (chosen < 0) {
            int exact = -1;
            int latest = -1;
            for (int i = 0; i < chronicleEvents_.size(); ++i) {
                const int eventYear = chronicleEvents_.at(i).toMap().value(QStringLiteral("year")).toInt();
                if (eventYear == year_) exact = i;
                if (eventYear <= year_ && !chronicleEvents_.at(i).toMap().value("battle").toBool()) latest = i;
            }
            chosen = exact >= 0 ? exact : latest;
        }
        if (chosen >= 0 && milestoneDismissed_ && dismissedMilestoneYear_ == year_ &&
            dismissedMilestoneIndex_ == chosen)
            chosen = -1;
    }
    QVariantMap active;
    if (chosen >= 0) {
        active = chronicleEvents_.at(chosen).toMap();
        active.insert(QStringLiteral("index"), chosen);
    }
    if (active != activeMilestone_ || chosen != activeMilestoneIndex_) {
        activeMilestone_ = active;
        activeMilestoneIndex_ = chosen;
        emit activeMilestoneChanged();
    }
}

// Use the outgoing tag's fade to read and decode the next snapshot. Only
// populate the cache here: a newer click may already have changed the target.
void AtlasController::prepareMilestone(int index) {
    if (index < 0 || index >= chronicleEvents_.size()) return;
    const int year = chronicleEvents_.at(index).toMap().value(QStringLiteral("year")).toInt();
    QJsonObject dynasty, phase;
    QString key;
    if (year == year_ || !resolveYear(year, &dynasty, &phase, &key) || snapshotCache_.contains(key)) return;
    const auto path = dataDir_ + QStringLiteral("/snapshots/") + key + QStringLiteral(".geojson");
    auto* watcher = new QFutureWatcher<Snapshot>(this);
    connect(watcher, &QFutureWatcher<Snapshot>::finished, this, [this, watcher, key, dir = dataDir_] {
        watcher->deleteLater();
        if (dir != dataDir_ || snapshotCache_.contains(key) || !watcher->future().resultCount()) return;
        snapshotCache_.insert(key, new Snapshot(watcher->result()));
    });
    auto promise = std::make_shared<QPromise<Snapshot>>();
    promise->start();
    watcher->setFuture(promise->future());
    QThreadPool::globalInstance()->start([path, promise] {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly)) {
            const auto bytes = file.readAll();
            const auto object = QJsonDocument::fromJson(bytes).object();
            if (object.value(QStringLiteral("type")) == QStringLiteral("FeatureCollection"))
                promise->addResult(Snapshot{object, bytes});
        }
        promise->finish();
    });
}

void AtlasController::openMilestone(int index) {
    if (index < 0 || index >= chronicleEvents_.size()) return;
    const int eventYear = chronicleEvents_.at(index).toMap().value(QStringLiteral("year")).toInt();
    forcedMilestoneIndex_ = index;
    milestoneDismissed_ = false;
    dismissedMilestoneYear_ = 0;
    dismissedMilestoneIndex_ = -1;
    if (eventYear != year_) {
        stopPersonPlayback();
        stopPlayback();
        if (!applyYear(eventYear, true)) return;
    }
    forcedMilestoneIndex_ = index;
    refreshActiveMilestone();
    emit milestoneOpened();
}

void AtlasController::closeMilestone() {
    if (activeMilestoneIndex_ >= 0) {
        dismissedMilestoneYear_ = year_;
        dismissedMilestoneIndex_ = activeMilestoneIndex_;
        milestoneDismissed_ = true;
    }
    forcedMilestoneIndex_ = -1;
    refreshActiveMilestone();
}

QVector<QPair<int, bool>> AtlasController::autoplayStops() const {
    QVector<QPair<int, bool>> result;
    if (territoryOnly_) {
        QSet<int> years;
        for (const QJsonValue& value : dynasties_) {
            const QJsonObject d = value.toObject();
            const int from = d.value(QStringLiteral("fromYear")).toInt();
            const int to = d.value(QStringLiteral("toYear")).toInt();
            if (from >= minYear_ && from <= maxYear_) years.insert(from);
            const QJsonArray phases = d.value(QStringLiteral("phases")).toArray();
            for (int i = 0; i < phases.size() - 1; ++i) {
                const int until = phases.at(i).toObject().value(QStringLiteral("until")).toInt();
                if (until > from && until < to && until >= minYear_ && until <= maxYear_) years.insert(until);
            }
        }
        QList<int> sorted = years.values();
        std::sort(sorted.begin(), sorted.end());
        for (int y : sorted) result.append({y, true});
        return result;
    }

    std::map<int, bool> stops;
    QHash<QString, QSet<int>> phaseYearsByDynasty;
    for (const QJsonValue& value : dynasties_) {
        const QJsonObject d = value.toObject();
        const int from = d.value(QStringLiteral("fromYear")).toInt();
        const int to = d.value(QStringLiteral("toYear")).toInt();
        if (from >= minYear_ && from <= maxYear_) stops[from] = true;
        QSet<int> phases;
        const QJsonArray phaseArray = d.value(QStringLiteral("phases")).toArray();
        for (int i = 0; i < phaseArray.size() - 1; ++i) {
            const int until = phaseArray.at(i).toObject().value(QStringLiteral("until")).toInt();
            if (until > from && until < to) phases.insert(until);
        }
        phaseYearsByDynasty.insert(d.value(QStringLiteral("key")).toString(), phases);
    }
    for (const QJsonValue& value : milestones_.value(QStringLiteral("features")).toArray()) {
        const QJsonObject p = value.toObject().value(QStringLiteral("properties")).toObject();
        const int year = p.value(QStringLiteral("year")).toInt();
        if (year < minYear_ || year > maxYear_) continue;
        const bool hold = phaseYearsByDynasty.value(p.value(QStringLiteral("dynasty")).toString()).contains(year);
        stops[year] = stops[year] || hold;
    }
    result.reserve(static_cast<int>(stops.size()));
    for (const auto& [year, hold] : stops) result.append({year, hold});
    return result;
}

QVector<int> AtlasController::stepYears() const {
    QVector<int> years;
    for (const auto& stop : autoplayStops()) years.append(stop.first);
    return years;
}

void AtlasController::stepNodeInternal(int direction) {
    const QVector<int> years = stepYears();
    if (years.isEmpty()) return;
    int target = year_;
    if (direction > 0) {
        for (int y : years) {
            if (y > year_) { target = y; break; }
        }
        if (target == year_) return;
    } else {
        for (int i = years.size() - 1; i >= 0; --i) {
            if (years.at(i) < year_) { target = years.at(i); break; }
        }
        if (target == year_) return;
    }
    applyYear(target);
}

void AtlasController::stepNode(int direction) {
    stopPlayback();
    stepNodeInternal(direction);
}

void AtlasController::updatePlayTimer() {
    const double speed = playSpeed_ > 0 ? playSpeed_ : 1.0;
    playTimer_->setInterval(std::max(20, static_cast<int>(std::lround(280.0 / speed))));
    updatePersonTimer();
}

void AtlasController::startPlayback() {
    if (playing_) return;
    if (year_ >= maxYear_ && !applyYear(minYear_)) return;
    playing_ = true;
    playHoldTicks_ = territoryOnly_ ? 10 : 4;
    updatePlayTimer();
    playTimer_->start();
    emit playingChanged();
}

void AtlasController::stopPlayback() {
    if (playTimer_) playTimer_->stop();
    playHoldTicks_ = 0;
    if (playing_) {
        playing_ = false;
        emit playingChanged();
    }
}

void AtlasController::togglePlayback() {
    if (playing_) stopPlayback();
    else startPlayback();
}

void AtlasController::cyclePlaySpeed() {
    static const double speeds[] = {1.0, 2.0, 4.0, 0.5};
    int index = 0;
    for (int i = 0; i < 4; ++i) {
        if (std::abs(speeds[i] - playSpeed_) < 1e-9) { index = i; break; }
    }
    playSpeed_ = speeds[(index + 1) % 4];
    updatePlayTimer();
    if (playTimer_->isActive()) playTimer_->start();
    emit playSpeedChanged();
}

void AtlasController::playTick() {
    if (!playing_) return;
    if (playHoldTicks_ > 0) {
        --playHoldTicks_;
        return;
    }
    if (year_ >= maxYear_) {
        stopPlayback();
        return;
    }
    const QVector<QPair<int, bool>> stops = autoplayStops();
    int next = maxYear_;
    bool hold = true;
    for (const auto& stop : stops) {
        if (stop.first > year_) {
            next = std::min(stop.first, maxYear_);
            hold = stop.second;
            break;
        }
    }
    if (next == year_) {
        stopPlayback();
        return;
    }
    playHoldTicks_ = (hold ? 10 : 4) - 1;
    if (!applyYear(next)) stopPlayback();
}

QVariantMap AtlasController::describeHit(const QVariantMap& properties) const {
    const bool english = locale_ == QStringLiteral("en");
    const auto tr = [this](const QString& zh, const QString& en) {
        return locale_ == QStringLiteral("en") ? en : zh;
    };
    const auto formatYearLocalized = [this](int year) {
        if (locale_ == QStringLiteral("en"))
            return year < 0 ? QStringLiteral("%1 BCE").arg(-year) : QStringLiteral("%1 CE").arg(year);
        return formatYear(year);
    };
    const auto localize = [this](const QString& zh, const QString& en = QString()) {
        if (locale_ != QStringLiteral("en")) return zh;
        if (!en.isEmpty()) return en;
        const QString translated =
            enLocale_.value(QStringLiteral("dict")).toObject().value(zh).toString();
        return translated.isEmpty() ? zh : translated;
    };
    const QString layer = properties.value(QStringLiteral("layer")).toString();
    const QString ancient = properties.value(QStringLiteral("ancient")).toString();
    const QString headline = properties.value(QStringLiteral("headline")).toString();
    const QString key = properties.value(QStringLiteral("key")).toString();
    const QString name = properties.value(QStringLiteral("name")).toString();
    const QString title = properties.value(QStringLiteral("title")).toString();
    const QString modern = properties.value(QStringLiteral("modern")).toString();

    const auto yearValue = [&](const QString& field) -> QString {
        bool ok = false;
        const int y = properties.value(field).toInt(&ok);
        return ok ? formatYearLocalized(y) : QString();
    };
    const auto dynastyName = [this](const QString& key) -> QString {
        if (key.isEmpty()) return QString();
        for (const QJsonValue& value : dynasties_) {
            const QJsonObject d = value.toObject();
            if (d.value(QStringLiteral("key")).toString() == key) {
                if (locale_ == QStringLiteral("en")) {
                    const QString name =
                        enLocale_.value(QStringLiteral("dynasties"))
                            .toObject()
                            .value(key)
                            .toObject()
                            .value(QStringLiteral("name"))
                            .toString();
                    if (!name.isEmpty()) return name;
                }
                return d.value(QStringLiteral("title")).toString();
            }
        }
        return key;
    };
    const auto sourceText = [this](const QString& dynasty, int year) -> QString {
        const QJsonArray groups =
            milestoneSources_.value(dynasty + QStringLiteral(":") + QString::number(year)).toArray();
        QStringList parts;
        for (const QJsonValue& groupValue : groups) {
            const QJsonArray group = groupValue.toArray();
            if (group.isEmpty()) continue;
            const QString book = group.at(0).toString();
            QStringList volumes;
            for (const QJsonValue& volume : group.at(1).toArray()) volumes << volume.toString();
            QString part = QStringLiteral("《%1》").arg(book);
            if (!volumes.isEmpty()) part += volumes.join(QStringLiteral("、"));
            parts << part;
        }
        return parts.join(QStringLiteral("；"));
    };

    QString kind;
    QString cardTitle;
    QString subtitle;
    QStringList lines;
    const auto appendSiteEvents =
        [this, english, &lines, &tr, &formatYearLocalized](const QString& siteName,
                                                           const QString& siteNameEn) {
        QVector<QPair<int, QString>> matches;
        for (const QJsonValue& value : placeEvents_) {
            const QJsonObject event = value.toObject();
            const QString site = event.value(QStringLiteral("site")).toString();
            const QString siteEn = event.value(QStringLiteral("siteEn")).toString();
            const bool nameMatch = !siteName.isEmpty() &&
                                   (site == siteName || site.startsWith(siteName) || siteName.startsWith(site));
            const bool enMatch = !siteNameEn.isEmpty() && siteEn == siteNameEn;
            if (!nameMatch && !enMatch) continue;
            const QJsonValue year = event.value(QStringLiteral("year"));
            if (!year.isDouble()) continue;
            const QString text = english ? event.value(QStringLiteral("en")).toString()
                                         : event.value(QStringLiteral("zh")).toString();
            matches.append({year.toInt(), text});
        }
        std::sort(matches.begin(), matches.end(), [](const auto& a, const auto& b) {
            return a.first > b.first;
        });
        int added = 0;
        for (const auto& match : matches) {
            if (match.first > year_) continue;
            if (added >= 6) break;
            lines << tr(QStringLiteral("史事：%1 · %2"), QStringLiteral("Site event: %1 · %2"))
                         .arg(formatYearLocalized(match.first), match.second);
            ++added;
        }
    };

    if (properties.value("modernReference").toBool() || properties.value("modernProvince").toBool()) {
        const bool province = properties.value("modernProvince").toBool();
        kind = province ? tr(QStringLiteral("现代省名"), QStringLiteral("Province"))
                        : tr(QStringLiteral("现代城市"), QStringLiteral("Modern city"));
        cardTitle = province ? localize(title, properties.value("label_en").toString())
                             : localize(modern, properties.value("modern_en").toString());
        subtitle = tr(QStringLiteral("现状地名参照"), QStringLiteral("Present-day reference"));
        lines << QStringLiteral("© OpenStreetMap contributors · ODbL 1.0");
    } else if (!ancient.isEmpty()) {
        kind = tr(QStringLiteral("古城"), QStringLiteral("Ancient city"));
        cardTitle = localize(ancient, properties.value(QStringLiteral("ancient_en")).toString());
        subtitle = modern.isEmpty()
                       ? QString()
                       : tr(QStringLiteral("今 %1"), QStringLiteral("Modern: %1"))
                             .arg(localize(modern, properties.value(QStringLiteral("modern_en")).toString()));
        const auto path = properties.value("adminPath").toString();
        if (!path.isEmpty()) {
            lines << path + " · " + properties.value("role").toString();
            lines << properties.value("adminEvidence").toString() + "　" + properties.value("adminNote").toString();
        }
        const QString remark = properties.value(QStringLiteral("remark")).toString();
        const QString remarkEn = english
                                     ? enLocale_.value(QStringLiteral("dict")).toObject().value(remark).toString()
                                     : remark;
        if (!remarkEn.isEmpty()) lines << remarkEn;
        if (properties.value(QStringLiteral("capital")).toBool())
            lines << tr(QStringLiteral("朝代都城"), QStringLiteral("Dynastic capital"));
        const QString dynasty = dynastyName(properties.value(QStringLiteral("dynasty")).toString());
        if (!dynasty.isEmpty())
            lines << tr(QStringLiteral("所属时期：%1"), QStringLiteral("Period: %1")).arg(dynasty);
        const QString from = yearValue(QStringLiteral("from"));
        const QString to = yearValue(QStringLiteral("to"));
        if (!from.isEmpty() && from == to)
            lines << tr("选录年份　%1", "Selected year  %1").arg(from);
        else if (!from.isEmpty())
            lines << tr(QStringLiteral("记录时段：%1 — %2"), QStringLiteral("Recorded: %1 — %2")).arg(from, to);
        const QString appear = yearValue(QStringLiteral("appear"));
        const QString vanish = yearValue(QStringLiteral("vanish"));
        // A half-open display interval does not date the founding or end of the city.
        const bool displayInterval = !from.isEmpty() && !to.isEmpty() && from == appear && !vanish.isEmpty() &&
            properties.value(QStringLiteral("to")).toLongLong() + 1 == properties.value(QStringLiteral("vanish")).toLongLong();
        if (!displayInterval && !appear.isEmpty())
            lines << tr(QStringLiteral("出现：%1"), QStringLiteral("Appeared: %1")).arg(appear);
        if (!displayInterval && !vanish.isEmpty())
            lines << tr(QStringLiteral("消失：%1"), QStringLiteral("Vanished: %1")).arg(vanish);
        const auto citation = properties.value("historyCitation").toString();
        if (!citation.isEmpty()) lines << tr("出处　%1", "Sources  %1").arg(citation);
        appendSiteEvents(ancient, properties.value(QStringLiteral("ancient_en")).toString());
    } else if (properties.contains(QStringLiteral("range_zh"))) {
        kind = tr(QStringLiteral("名关"), QStringLiteral("Pass"));
        cardTitle = localize(title, properties.value(QStringLiteral("title_en")).toString());
        subtitle = modern.isEmpty()
                       ? QString()
                       : tr(QStringLiteral("今 %1"), QStringLiteral("Modern: %1"))
                             .arg(localize(modern, properties.value(QStringLiteral("modern_en")).toString()));
        const QString range = english ? properties.value(QStringLiteral("range_en")).toString()
                                      : properties.value(QStringLiteral("range_zh")).toString();
        if (!range.isEmpty()) lines << range;
        const QString span = properties.value(QStringLiteral("displayRange")).toString();
        if (!span.isEmpty()) {
            lines << tr(QStringLiteral("选录时段：%1 年"), QStringLiteral("Shown: %1")).arg(span);
        } else {
            const QString appear = yearValue(QStringLiteral("appear"));
            const QString vanish = yearValue(QStringLiteral("vanish"));
            if (!appear.isEmpty()) lines << tr(QStringLiteral("出现：%1"), QStringLiteral("Appeared: %1")).arg(appear);
            if (!vanish.isEmpty()) lines << tr(QStringLiteral("消失：%1"), QStringLiteral("Vanished: %1")).arg(vanish);
        }
        const QString detail = english
                                   ? passDetails_.value(key).toObject().value(QStringLiteral("chokepointEn")).toString()
                                   : passDetails_.value(key).toObject().value(QStringLiteral("chokepointZh")).toString();
        if (!detail.isEmpty()) lines << detail;
        appendSiteEvents(title, properties.value(QStringLiteral("title_en")).toString());
    } else if (!headline.isEmpty()) {
        kind = layer == "battle" ? tr("战役", "Battle") : tr("大事", "Event");
        const auto [headlineEn, siteEn] = eventEnglish(QJsonObject::fromVariantMap(properties));
        cardTitle = localize(headline, headlineEn);
        const auto site = localize(properties.value("site").toString(), siteEn);
        const QString year = yearValue(QStringLiteral("year"));
        subtitle = year;
        if (!site.isEmpty()) {
            if (!subtitle.isEmpty()) subtitle += QStringLiteral(" · ");
            subtitle += site;
        }
        const QString dynasty = dynastyName(properties.value(QStringLiteral("dynasty")).toString());
        if (!dynasty.isEmpty())
            lines << tr(QStringLiteral("所属时期：%1"), QStringLiteral("Period: %1")).arg(dynasty);
        const auto detail = localize(properties.value("detail").toString(), properties.value("detail_en").toString());
        if (!detail.isEmpty()) lines << detail;
        QString source = properties.value("source").toString();
        if (source.isEmpty()) source = sourceText(properties.value("dynasty").toString(), properties.value("year").toInt());
        if (!source.isEmpty())
            lines << tr(QStringLiteral("出处：%1"), QStringLiteral("Source: %1")).arg(source);
    } else if (layer == "evidence") {
        kind = tr("史料示意", "Historical sketch");
        cardTitle = localize(title, properties.value("title_en").toString());
        subtitle = formatYearLocalized(year_) + " · " + localize(properties.value("kind").toString(),
                                                                  properties.value("kind_en").toString());
        for (const QString field : {"detail", "limits"}) {
            const auto text = localize(properties.value(field).toString(), properties.value(field + "_en").toString());
            if (!text.isEmpty()) lines << text;
        }
        const auto source = properties.value("source").toString();
        if (!source.isEmpty()) lines << tr("出处　", "Sources  ") + source;
    } else if (!key.isEmpty() && properties.contains(QStringLiteral("summary"))) {
        kind = properties.value("kind").toString() == "wall" ? tr("长城", "Great Wall") : tr("交通", "Route");
        cardTitle = localize(title, properties.value(QStringLiteral("title_en")).toString());
        subtitle = layer == "corridor" ? tr("线路示意", "Schematic route") : localize(properties.value("kind").toString());
        lines << localize(properties.value("summary").toString(), properties.value("summary_en").toString());
        const auto via = properties.value("via").toString();
        if (!via.isEmpty()) lines << tr("途经 %1", "Via %1").arg(via);
        const QString from = yearValue(QStringLiteral("from"));
        const QString to = yearValue(QStringLiteral("to"));
        if (!from.isEmpty())
            lines << tr(QStringLiteral("选录时段 %1 — %2"), QStringLiteral("Shown %1 — %2")).arg(from, to);
    } else if (layer == QStringLiteral("polity")) {
        kind = tr(QStringLiteral("政权"), QStringLiteral("Polity"));
        cardTitle = localize(title, properties.value(QStringLiteral("title_en")).toString());
        subtitle = dynastyName(dynastyKey_);
        const QString role = properties.value(QStringLiteral("role")).toString();
        QString roleText;
        if (role == QStringLiteral("main")) roleText = tr(QStringLiteral("主要政权"), QStringLiteral("Main polity"));
        else if (role == QStringLiteral("protectorate")) roleText = tr(QStringLiteral("藩属/羁縻"), QStringLiteral("Protectorate / Tributary"));
        else if (role == QStringLiteral("neighbor")) roleText = tr(QStringLiteral("周边政权"), QStringLiteral("Surrounding polity"));
        else roleText = localize(role);
        if (!roleText.isEmpty()) lines << tr(QStringLiteral("角色：%1"), QStringLiteral("Role: %1")).arg(roleText);
        const QString category = properties.value(QStringLiteral("category")).toString();
        if (!category.isEmpty()) lines << tr(QStringLiteral("类别：%1"), QStringLiteral("Category: %1")).arg(localize(category));
        const QString tint = properties.value(QStringLiteral("tint")).toString();
        if (!tint.isEmpty()) lines << tr(QStringLiteral("颜色：%1"), QStringLiteral("Color: %1")).arg(tint);
        QJsonObject profile;
        for (const QJsonValue& profileValue : polityProfiles_) {
            const QJsonObject candidate = profileValue.toObject();
            bool matched = candidate.value(QStringLiteral("zh")).toString() == title;
            for (const QJsonValue& value : candidate.value(QStringLiteral("titles")).toArray()) {
                if (value.toString() == title) matched = true;
            }
            for (const QJsonValue& value : candidate.value(QStringLiteral("aliases")).toArray()) {
                if (value.toString() == title) matched = true;
            }
            if (matched) {
                profile = candidate;
                break;
            }
        }
        if (!profile.isEmpty()) {
            const QJsonValue from = profile.value(QStringLiteral("from"));
            const QJsonValue to = profile.value(QStringLiteral("to"));
            if (from.isDouble() && to.isDouble())
                lines << tr(QStringLiteral("存续：%1 — %2"), QStringLiteral("Span: %1 — %2"))
                             .arg(formatYearLocalized(from.toInt()), formatYearLocalized(to.toInt()));
            const QString seat = english ? profile.value(QStringLiteral("seatEn")).toString()
                                         : profile.value(QStringLiteral("seatZh")).toString();
            if (!seat.isEmpty()) lines << tr(QStringLiteral("都城：%1"), QStringLiteral("Capital: %1")).arg(seat);
            const QString rulers = english ? profile.value(QStringLiteral("rulersEn")).toString()
                                           : profile.value(QStringLiteral("rulersZh")).toString();
            if (!rulers.isEmpty()) lines << tr(QStringLiteral("君主：%1"), QStringLiteral("Rulers: %1")).arg(rulers);
            const QString summary = english ? profile.value(QStringLiteral("summaryEn")).toString()
                                            : profile.value(QStringLiteral("summaryZh")).toString();
            if (!summary.isEmpty()) lines << summary;
        } else if (!dynastySeat_.isEmpty()) {
            QString seat = dynastySeat_;
            if (english)
                seat = enLocale_.value(QStringLiteral("dynasties")).toObject()
                           .value(dynastyKey_).toObject().value(QStringLiteral("capital")).toString();
            if (!seat.isEmpty()) lines << tr(QStringLiteral("都城：%1"), QStringLiteral("Capital: %1")).arg(seat);
        }
    } else if (layer == QStringLiteral("prefecture")) {
        kind = tr(QStringLiteral("州道"), QStringLiteral("Prefecture"));
        cardTitle = localize(title, properties.value(QStringLiteral("title_en")).toString());
        subtitle = localize(properties.value(QStringLiteral("category")).toString());
        lines << tr(QStringLiteral("所属时期：%1"), QStringLiteral("Period: %1"))
                     .arg(dynastyName(dynastyKey_));
    } else if (layer == QStringLiteral("region")) {
        kind = tr(QStringLiteral("政区"), QStringLiteral("Region"));
        cardTitle = localize(title, properties.value(QStringLiteral("title_en")).toString());
        subtitle = localize(properties.value(QStringLiteral("category")).toString());
        lines << tr(QStringLiteral("所属时期：%1"), QStringLiteral("Period: %1"))
                     .arg(dynastyName(dynastyKey_));
    } else if (!name.isEmpty()) {
        kind = tr(QStringLiteral("水系"), QStringLiteral("Water"));
        cardTitle = localize(name, properties.value(QStringLiteral("title_en")).toString());
        subtitle = localize(properties.value(QStringLiteral("kind")).toString(), properties.value("kind_en").toString());
        const QString span = properties.value(QStringLiteral("displayRange")).toString();
        if (!span.isEmpty() && properties.contains("appear"))
            lines << tr(QStringLiteral("选录时段：%1 年"), QStringLiteral("Shown: %1")).arg(span);
        const QString note = localize(properties.value("remark").toString(), properties.value("remark_en").toString());
        if (!note.isEmpty()) lines << note;
        const QJsonValue rank = QJsonValue::fromVariant(properties.value(QStringLiteral("rank")));
        if (rank.isDouble() && note.isEmpty())
            lines << tr(QStringLiteral("等级：%1"), QStringLiteral("Rank: %1")).arg(rank.toInt());
    } else if (!title.isEmpty()) {
        kind = tr(QStringLiteral("要素"), QStringLiteral("Feature"));
        cardTitle = localize(title, properties.value(QStringLiteral("title_en")).toString());
    }

    if (cardTitle.isEmpty()) return {};
    QVariantMap card;
    card.insert(QStringLiteral("kind"), kind);
    card.insert(QStringLiteral("title"), cardTitle);
    card.insert(QStringLiteral("subtitle"), subtitle);
    card.insert(QStringLiteral("body"), lines.join(QLatin1Char('\n')));
    card.insert(QStringLiteral("properties"), properties);
    if (layer == "battle") card.insert("journeys", journeyLinks(QJsonArray::fromVariantList(properties.value("journeys").toList())));
    const auto links = relatedRecords(properties);
    if (!links.isEmpty()) card.insert("relatedRecords", links);
    const QJsonValue eventYear = QJsonValue::fromVariant(properties.value(QStringLiteral("year")));
    if (eventYear.isDouble()) card.insert(QStringLiteral("year"), eventYear.toInt());
    return card;
}

QJsonObject AtlasController::mapRecord(const QString& group, int index, int year) const {
    const QJsonObject* source = nullptr;
    if (group == "settlement") source = &settlements_;
    else if (group == "province") source = &modernProvinceLabels_;
    else if (group == "pass") source = &passes_;
    else if (group == "river") source = &hydroRivers_;
    else if (group == "lake") source = &hydroLakes_;
    else if (group == "evidence") source = &evidence_;
    else if (group == "corridor") source = &corridors_;
    else if (group == "milestone") source = &milestones_;
    if (!source) return {};
    const auto features = source->value("features").toArray();
    if (index < 0 || index >= features.size()) return {};
    const auto feature = features.at(index).toObject();
    const auto props = feature.value("properties").toObject();
    if (group == "corridor" ? !corridorActive(props, year) : !visibleAtYear(props, year)) return {};
    if (group == "milestone" && props.value("layer") == "battle" && props.value("year").toInt() != year) return {};
    if (group == "settlement" || group == "milestone") {
        QString dynasty = dynastyKey_;
        if (year != year_) {
            dynasty.clear();
            for (const auto& item : dynasties_) {
                const auto band = item.toObject();
                if (band.value("fromYear").toInt() <= year && year <= band.value("toYear").toInt())
                    dynasty = band.value("key").toString();
            }
        }
        if (dynasty.isEmpty() || props.value("dynasty").toString() != dynasty) return {};
    }
    return feature;
}

bool AtlasController::openMapResult(const QVariantMap& result) {
    bool validYear = false, validIndex = false;
    const int year = result.value("year").toInt(&validYear);
    const int index = result.value("mapIndex").toInt(&validIndex);
    const auto group = result.value("mapGroup").toString();
    if (!validYear || !validIndex || year < minYear_ || year > maxYear_ || year == 0) return false;
    const auto feature = mapRecord(group, index, year);
    if (feature.isEmpty()) return false;
    setYear(year);
    if (year_ != year) return false;
    closePlaceTrace();
    closePerson();
    if (group == "province") setLayerGroupVisible("modernProvinceNames", true);
    if (group == "settlement") setLayerGroupVisible("settlements", true);
    if (group == "evidence") setLayerGroupVisible("evidence", true);
    if (group == "river" || group == "lake") setLayerGroupVisible("hydro", true);
    if (group == "milestone") setLayerGroupVisible("milestones", true);
    if (group == "corridor") {
        if (!corridorFocus_.isEmpty() && corridorFocus_ != corridorGroupForProperties(feature.value("properties").toObject()))
            clearCorridorFocus();
        setLayerGroupVisible("corridors", true);
    }
    auto hit = feature.toVariantMap();
    auto properties = hit.value("properties").toMap();
    properties.insert("_atlasGroup", group);
    properties.insert("_atlasIndex", index);
    hit.insert("properties", properties);
    selectFeatures({hit});
    return !selection_.isEmpty();
}

QVariantMap AtlasController::pickHit(const QVariantList& hits) const {
    int bestScore = -1;
    QVariantMap best;
    for (const QVariant& value : hits) {
        const QVariantMap hit = value.toMap();
        const QVariantMap properties = hit.value(QStringLiteral("properties")).toMap();
        int score = 1;
        if (properties.value("_atlasGroup") == "evidence") {
            if (!layerVisibility_.value("history-evidence-fill", true)) continue;
            // Keep cities and battles clickable. A boundary drawn on a river takes precedence over it.
            score = properties.value("kindCode") == "agreement" ? 4 : 1;
        } else if (properties.contains(QStringLiteral("ancient"))) score = 5;
        else if (properties.contains(QStringLiteral("headline"))) score = 6;
        else if (properties.contains(QStringLiteral("range_zh"))) score = 5;
        else if (properties.value("_atlasGroup").toString() == "river" ||
                 properties.value("_atlasGroup").toString() == "lake" ||
                 properties.value("_atlasGroup").toString() == "corridor") score = 3;
        else if (properties.contains(QStringLiteral("summary"))) score = 3;
        else if (properties.contains(QStringLiteral("name"))) score = 2;
        else if (properties.value(QStringLiteral("layer")).toString() == QStringLiteral("polity") ||
                 properties.value(QStringLiteral("layer")).toString() == QStringLiteral("region") ||
                 properties.value(QStringLiteral("layer")).toString() == QStringLiteral("prefecture"))
            score = 2;
        if (score <= bestScore) continue;
        // queryRenderedFeatures returns only the polygon piece that was hit.
        // Look the feature up in the snapshot so a selected MultiPolygon (for
        // example 吴 in 264) keeps all of its parts in the highlight and bounds.
        const QString layer = properties.value(QStringLiteral("layer")).toString();
        const QString title = properties.value(QStringLiteral("title")).toString();
        QJsonObject feature;
        if (properties.contains(QStringLiteral("_atlasGroup"))) {
            bool ok = false;
            const int index = properties.value(QStringLiteral("_atlasIndex")).toInt(&ok);
            if (!ok) continue;
            if (properties.value("_atlasGroup").toString() == "milestone" && territoryOnly_) continue;
            feature = mapRecord(properties.value("_atlasGroup").toString(), index, year_);
            if (feature.isEmpty()) continue;
            if (properties.value("_atlasGroup").toString() == "corridor" && !corridorFocus_.isEmpty() &&
                corridorGroupForProperties(feature.value("properties").toObject()) != corridorFocus_) continue;
        } else {
            feature = snapshotFeature(layer, title);
        }
        QVariantMap fullProperties = properties;
        QVariant geometry = hit.value(QStringLiteral("geometry"));
        if (!feature.isEmpty()) {
            fullProperties = feature.value(QStringLiteral("properties")).toObject().toVariantMap();
            geometry = feature.value(QStringLiteral("geometry")).toObject().toVariantMap();
        }
        QVariantMap card = describeHit(fullProperties);
        if (card.isEmpty()) continue;
        if (properties.value("_atlasGroup").toString() == "milestone" && layer == "battle")
            card.insert("milestoneIndex", properties.value("_atlasIndex").toInt());
        card.insert(QStringLiteral("geometry"), geometry);
        bestScore = score;
        best = card;
    }
    return best;
}

void AtlasController::selectFeatures(const QVariantList& hits) {
    const QVariantMap card = pickHit(hits);
    if (card.contains("milestoneIndex")) {
        for (int i = 0; i < chronicleEvents_.size(); ++i) {
            if (chronicleEvents_.at(i).toMap().value("mapIndex") != card.value("milestoneIndex")) continue;
            forcedMilestoneIndex_ = i;
            milestoneDismissed_ = false;
            refreshActiveMilestone();
            break;
        }
    }
    if (card == selection_) return;
    selection_ = card;
    appendPlaceGenealogy(selection_);
    appendModernProvinces(selection_);
    rebuildSelectionBounds();
    emit selectionChanged();
    emit sourceUpdated(QStringLiteral("atlas-highlight"), sourceParams(highlightData(selection_)));
}

void AtlasController::clearSelection() {
    if (selection_.isEmpty()) return;
    selection_.clear();
    rebuildSelectionBounds();
    emit selectionChanged();
    emit sourceUpdated(QStringLiteral("atlas-highlight"), sourceParams(emptyCollection()));
}

void AtlasController::hoverFeatures(const QVariantList& hits) {
    const QVariantMap card = pickHit(hits);
    if (card == hoverInfo_) return;
    hoverInfo_ = card;
    emit hoverInfoChanged();
    emit sourceUpdated(QStringLiteral("atlas-hover-highlight"), sourceParams(highlightData(hoverInfo_)));
}

void AtlasController::clearHover() {
    if (hoverInfo_.isEmpty()) return;
    hoverInfo_.clear();
    emit hoverInfoChanged();
    emit sourceUpdated(QStringLiteral("atlas-hover-highlight"), sourceParams(emptyCollection()));
}

QJsonObject AtlasController::highlightData(const QVariantMap& card) const {
    // Do not paint a solid highlight over a deliberately dashed reference course.
    if (card.value("properties").toMap().value("kindCode") == "agreement") return emptyCollection();
    const QVariant geometry = card.value(QStringLiteral("geometry"));
    if (!geometry.isValid() || geometry.isNull()) return emptyCollection();
    const QJsonObject feature{
        {QStringLiteral("type"), QStringLiteral("Feature")},
        {QStringLiteral("properties"), QJsonValue::fromVariant(card.value(QStringLiteral("properties")))},
        {QStringLiteral("geometry"), QJsonValue::fromVariant(geometry)},
    };
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("FeatureCollection")},
                       {QStringLiteral("features"), QJsonArray{feature}}};
}

void AtlasController::rebuildLegend() {
    legendItems_.clear();
    legendMeta_.clear();
    QSet<QString> seen;
    for (const QJsonValue& value : snapshot_.value(QStringLiteral("features")).toArray()) {
        const QJsonObject p = value.toObject().value(QStringLiteral("properties")).toObject();
        if (p.value(QStringLiteral("layer")).toString() != QStringLiteral("polity")) continue;
        const QString role = p.value(QStringLiteral("role")).toString();
        if (role == QStringLiteral("neighbor")) continue;
        const QString title = p.value(QStringLiteral("title")).toString();
        if (title.isEmpty() || seen.contains(title)) continue;
        seen.insert(title);
        QString titleEn = p.value(QStringLiteral("title_en")).toString();
        if (titleEn.isEmpty())
            titleEn = enLocale_.value(QStringLiteral("dict")).toObject().value(title).toString();
        legendItems_.append(QVariantMap{
            {QStringLiteral("title"), title},
            {QStringLiteral("titleEn"), titleEn},
            {QStringLiteral("tint"), p.value(QStringLiteral("tint")).toString()},
            {QStringLiteral("role"), role},
        });
    }

    const bool english = locale_ == QStringLiteral("en");
    QJsonObject currentDynasty;
    for (const QJsonValue& value : dynasties_) {
        const QJsonObject dynasty = value.toObject();
        if (dynasty.value(QStringLiteral("key")).toString() == dynastyKey_) {
            currentDynasty = dynasty;
            break;
        }
    }
    const auto shortYear = [english](int year) {
        if (year <= 0) return english ? QStringLiteral("%1 BCE").arg(-year) : QStringLiteral("前%1").arg(-year);
        return QString::number(year);
    };

    QString badge = english ? dynastyTitle() : currentDynasty.value(QStringLiteral("badge")).toString();
    if (badge.isEmpty()) badge = dynastyTitle();
    QVariantList dots;
    int phaseIndex = 0;
    const QJsonArray phases = currentDynasty.value(QStringLiteral("phases")).toArray();
    if (phases.size() > 1) {
        const int fromYear = currentDynasty.value(QStringLiteral("fromYear")).toInt();
        const int toYear = currentDynasty.value(QStringLiteral("toYear")).toInt();
        phaseIndex = phases.size() - 1;
        for (int i = 0; i < phases.size(); ++i) {
            if (year_ < phases.at(i).toObject().value(QStringLiteral("until")).toInt()) {
                phaseIndex = i;
                break;
            }
        }
        for (int i = 0; i < phases.size(); ++i) {
            const int startYear = i == 0 ? fromYear
                                         : phases.at(i - 1).toObject().value(QStringLiteral("until")).toInt();
            const int until = phases.at(i).toObject().value(QStringLiteral("until")).toInt();
            const int endYear = i == phases.size() - 1
                ? std::max(until - 1, std::min(toYear, maxYear_)) : until - 1;
            dots.append(QVariantMap{
                {QStringLiteral("index"), i},
                {QStringLiteral("startYear"), startYear},
                {QStringLiteral("endYear"), endYear},
                {QStringLiteral("active"), i == phaseIndex},
                {QStringLiteral("range"), shortYear(startYear) + QStringLiteral("—") + shortYear(endYear)},
            });
        }
        const int startYear = phaseIndex == 0 ? fromYear
                                              : phases.at(phaseIndex - 1).toObject().value(QStringLiteral("until")).toInt();
        const int until = phases.at(phaseIndex).toObject().value(QStringLiteral("until")).toInt();
        const int endYear = phaseIndex == phases.size() - 1
            ? std::max(until - 1, std::min(toYear, maxYear_)) : until - 1;
        const auto range = startYear == endYear ? shortYear(startYear) : shortYear(startYear) + QStringLiteral("—") + shortYear(endYear);
        badge = QStringLiteral("%1 · %2 %3/%4 (%5)")
                    .arg(badge)
                    .arg(english ? QStringLiteral("Stage") : QStringLiteral("阶段"))
                    .arg(phaseIndex + 1)
                    .arg(phases.size())
                    .arg(range);
    }

    QString caption = snapshot_.value(QStringLiteral("caption")).toString();
    if (english) {
        const QString translated =
            enLocale_.value(QStringLiteral("dict")).toObject().value(caption).toString();
        if (!translated.isEmpty()) caption = translated;
    }
    const int captionDot = caption.indexOf(QStringLiteral("·"));
    if (captionDot >= 0) caption = caption.mid(captionDot + 1).trimmed();

    const auto colors = manifest_.value("seatColors").toObject();
    if (!colors.isEmpty()) {
        for (auto it = colors.begin(); it != colors.end(); ++it) {
            const QString group = "seats/" + it.key();
            if (legendBounds(group).isEmpty()) continue;
            legendItems_.append(QVariantMap{{"title", it.key()}, {"tint", it.value().toString()}, {"seatGroup", group}});
            if (!historicalBoundaries())
                caption = english ? "Selected sites by polity. No borders shown." : "城址按政权分色，未绘疆界";
        }
    }
    QVariantList sketches;
    const auto features = evidence_.value("features").toArray();
    for (int i = 0; i < features.size(); ++i) {
        const auto p = features.at(i).toObject().value("properties").toObject();
        if (!visibleAtYear(p, year_)) continue;
        sketches.append(QVariantMap{{"mapGroup", "evidence"}, {"mapIndex", i}, {"year", year_},
                                    {"title", p.value("title").toString()}, {"titleEn", p.value("title_en").toString()},
                                    {"tint", p.value("tint").toString()}});
    }
    if (!sketches.isEmpty()) {
        caption = english ? "Historical sketches · approximate extent" : "史料示意 · 范围为推定";
        if (!layerVisibility_.value("history-evidence-fill", true))
            caption = english ? "Sketches hidden · select one to show" : "示意已隐藏，点选下方条目恢复";
    }
    bool hasNeighbors = false;
    for (const QJsonValue& value : snapshot_.value(QStringLiteral("features")).toArray()) {
        const QJsonObject p = value.toObject().value(QStringLiteral("properties")).toObject();
        if (p.value(QStringLiteral("layer")).toString() == QStringLiteral("polity") &&
            p.value(QStringLiteral("role")).toString() == QStringLiteral("neighbor")) {
            hasNeighbors = true;
            break;
        }
    }

    QSet<QString> activeCorridorGroups;
    for (const auto& value : corridors_.value("features").toArray()) {
        const auto p = value.toObject().value("properties").toObject();
        if (corridorActive(p, year_)) activeCorridorGroups.insert(corridorGroupForProperties(p));
    }
    QVariantList corridors;
    QString focusLabel;
    const auto addCorridor = [&](const QString& kind, const QString& group, const QString& zh,
                                 const QString& en, const QString& color) {
        if (!activeCorridorGroups.contains(group)) return;
        const auto label = english ? en : zh;
        if (corridorFocus_ == group) focusLabel = label;
        corridors.append(QVariantMap{{"kind", kind}, {"group", group}, {"label", label},
                                     {"color", color}, {"dash", QVariantList{4, 2}}});
    };
    addCorridor("wall", "wall", "长城", "Great Wall", "#5a3826");
    addCorridor("canal", "canal", "大运河", "Grand Canal", "#036e68");
    addCorridor("road", "silk_land", "陆上丝路", "Silk Road", "#ab5108");
    addCorridor("road", "zhidao", "秦直道", "Qin Direct Road", "#983928");
    addCorridor("road", "road", "古驿道", "Post roads", "#803c77");
    if (year_ >= 1405 && year_ <= 1433)
        addCorridor("sea", "sea", "海上丝路 / 郑和航线", "Maritime Silk Road / Zheng He", "#235789");
    else
        addCorridor("sea", "sea", "海上丝绸之路", "Maritime Silk Road", "#235789");

    legendMeta_ = QVariantMap{
        {QStringLiteral("badge"), badge},
        {QStringLiteral("caption"), caption},
        {QStringLiteral("phaseIndex"), phaseIndex},
        {QStringLiteral("phaseCount"), phases.size()},
        {QStringLiteral("dots"), dots},
        {QStringLiteral("hasNeighbors"), hasNeighbors},
        {"sketches", sketches},
        {"sketchesVisible", layerVisibility_.value("history-evidence-fill", true)},
        {QStringLiteral("hasPasses"), dynastyKey_ != QStringLiteral("prc") && !legendBounds(QStringLiteral("passes")).isEmpty()},
        {QStringLiteral("corridors"), corridors},
        {QStringLiteral("focusGroup"), corridorFocus_},
        {QStringLiteral("focusLabel"), focusLabel},
    };
    emit legendMetaChanged();
}

void AtlasController::rebuildSelectionBounds() {
    selectionBounds_.clear();
    const QVariant geometry = selection_.value(QStringLiteral("geometry"));
    if (!geometry.isValid() || geometry.isNull()) return;
    bool has = false;
    double west = 0.0, south = 0.0, east = 0.0, north = 0.0;
    const std::function<void(const QVariant&)> visit = [&](const QVariant& value) {
        if (value.typeId() == QMetaType::QVariantList) {
            const QVariantList list = value.toList();
            if (list.size() >= 2 && list.at(0).canConvert<double>() &&
                list.at(1).canConvert<double>()) {
                const double lon = list.at(0).toDouble();
                const double lat = list.at(1).toDouble();
                if (!has) {
                    west = east = lon;
                    south = north = lat;
                    has = true;
                } else {
                    west = std::min(west, lon);
                    east = std::max(east, lon);
                    south = std::min(south, lat);
                    north = std::max(north, lat);
                }
                return;
            }
            for (const QVariant& item : list) visit(item);
        } else if (value.typeId() == QMetaType::QVariantMap) {
            const QVariantMap map = value.toMap();
            const auto it = map.constFind(QStringLiteral("coordinates"));
            if (it != map.constEnd()) visit(*it);
        }
    };
    visit(geometry);
    if (has) {
        selectionBounds_ = QVariantMap{
            {QStringLiteral("west"), west}, {QStringLiteral("south"), south},
            {QStringLiteral("east"), east}, {QStringLiteral("north"), north},
        };
    }
}

void AtlasController::appendPlaceGenealogy(QVariantMap& card) const {
    const QString kind = card.value(QStringLiteral("kind")).toString();
    if (kind != QStringLiteral("古城") && kind != QStringLiteral("名关") &&
        kind != QStringLiteral("Ancient city") && kind != QStringLiteral("Pass"))
        return;
    const QVariantMap geometry = card.value(QStringLiteral("geometry")).toMap();
    if (geometry.value(QStringLiteral("type")).toString() != QStringLiteral("Point")) return;
    const QVariantList coordinate = geometry.value(QStringLiteral("coordinates")).toList();
    if (coordinate.size() != 2) return;
    const double longitude = coordinate.at(0).toDouble();
    const double latitude = coordinate.at(1).toDouble();

    QHash<QString, int> targetYears;
    for (const auto& value : dynasties_) {
        const QJsonObject period = value.toObject();
        const QString key = period.value(QStringLiteral("key")).toString();
        const int focus = period.value(QStringLiteral("focusYear")).toInt(period.value(QStringLiteral("fromYear")).toInt());
        targetYears.insert(key, key == dynastyKey_ ? year_ : focus);
    }
    QHash<QString, double> bestDistance;
    QHash<QString, QJsonObject> bestFeature;
    const double cosLat = std::cos(latitude * kPi / 180.0);
    for (const QJsonValue& value : settlements_.value(QStringLiteral("features")).toArray()) {
        const QJsonObject feature = value.toObject();
        const QJsonObject p = feature.value(QStringLiteral("properties")).toObject();
        const QString dynasty = p.value(QStringLiteral("dynasty")).toString();
        if (!targetYears.contains(dynasty) || !visibleAtYear(p, targetYears.value(dynasty))) continue;
        const QJsonArray coord = feature.value(QStringLiteral("geometry"))
                                     .toObject()
                                     .value(QStringLiteral("coordinates"))
                                     .toArray();
        if (coord.size() != 2) continue;
        const double dLon = (coord.at(0).toDouble() - longitude) * cosLat;
        const double dLat = coord.at(1).toDouble() - latitude;
        const double distance = std::sqrt(dLon * dLon + dLat * dLat);
        if (!bestDistance.contains(dynasty) || distance < bestDistance.value(dynasty)) {
            bestDistance.insert(dynasty, distance);
            bestFeature.insert(dynasty, feature);
        }
    }

    QVariantList rows;
    for (const QJsonValue& value : dynasties_) {
        const QJsonObject dynasty = value.toObject();
        const QString key = dynasty.value(QStringLiteral("key")).toString();
        if (key == QStringLiteral("prc") || !bestDistance.contains(key)) continue;
        if (bestDistance.value(key) > 1.6) continue;
        const QJsonObject p = bestFeature.value(key).value(QStringLiteral("properties")).toObject();
        rows.append(QVariantMap{
            {QStringLiteral("dynasty"), dynasty.value(QStringLiteral("title")).toString()},
            {QStringLiteral("dynastyKey"), key},
            {QStringLiteral("ancient"), p.value(QStringLiteral("ancient")).toString()},
            {QStringLiteral("modern"), p.value(QStringLiteral("modern")).toString()},
            {QStringLiteral("year"), targetYears.value(key)},
        });
    }
    if (!rows.isEmpty()) card.insert(QStringLiteral("genealogy"), rows);
}

void AtlasController::appendModernProvinces(QVariantMap& card) const {
    const QString kind = card.value(QStringLiteral("kind")).toString();
    if (kind != QStringLiteral("政区") && kind != QStringLiteral("Region") &&
        kind != QStringLiteral("州道") && kind != QStringLiteral("Prefecture"))
        return;
    const QVariantMap properties = card.value(QStringLiteral("properties")).toMap();
    const QString layer = properties.value(QStringLiteral("layer")).toString();
    if (layer != QStringLiteral("region") && layer != QStringLiteral("prefecture")) return;
    const QJsonObject regionGeometry =
        QJsonObject::fromVariantMap(card.value(QStringLiteral("geometry")).toMap());
    const QVariantList anchor = properties.value(QStringLiteral("anchor")).toList();
    const bool hasAnchor = anchor.size() == 2;
    const double anchorLon = hasAnchor ? anchor.at(0).toDouble() : 0.0;
    const double anchorLat = hasAnchor ? anchor.at(1).toDouble() : 0.0;
    QStringList provinces;
    QSet<QString> seen;
    for (const QJsonValue& value :
         modernProvinces_.value(QStringLiteral("features")).toArray()) {
        const QJsonObject feature = value.toObject();
        const QJsonObject p = feature.value(QStringLiteral("properties")).toObject();
        const QString title = p.value(QStringLiteral("title")).toString();
        if (title.isEmpty() || seen.contains(title)) continue;
        const QJsonObject geometry = feature.value(QStringLiteral("geometry")).toObject();
        const QJsonArray provinceAnchor = p.value(QStringLiteral("anchor")).toArray();
        bool overlaps = false;
        if (provinceAnchor.size() == 2) {
            overlaps = pointInPolygonGeometry(regionGeometry, provinceAnchor.at(0).toDouble(),
                                              provinceAnchor.at(1).toDouble());
        }
        if (!overlaps && hasAnchor) {
            overlaps = pointInPolygonGeometry(geometry, anchorLon, anchorLat);
        }
        if (!overlaps) continue;
        seen.insert(title);
        provinces << title;
    }
    if (!provinces.isEmpty()) card.insert(QStringLiteral("modernProvinces"), provinces);
}

void AtlasController::selectFeature(const QString& layer, const QString& title) {
    const QJsonObject feature = snapshotFeature(layer, title);
    if (feature.isEmpty()) return;
    const QVariantMap properties = feature.value(QStringLiteral("properties")).toObject().toVariantMap();
    QVariantMap card = describeHit(properties);
    if (card.isEmpty()) return;
    card.insert(QStringLiteral("geometry"),
                feature.value(QStringLiteral("geometry")).toObject().toVariantMap());
    selection_ = card;
    appendPlaceGenealogy(selection_);
    appendModernProvinces(selection_);
    rebuildSelectionBounds();
    emit selectionChanged();
    emit sourceUpdated(QStringLiteral("atlas-highlight"), sourceParams(highlightData(selection_)));
}

QVariantList AtlasController::search(const QString& query, int limit) const {
    const QString needle = query.trimmed();
    QVariantList results;
    if (needle.isEmpty() || limit <= 0) return results;
    QString pinyinNeedle = needle.toLower();
    pinyinNeedle.remove(QLatin1Char(' '));
    pinyinNeedle.remove(QLatin1Char('\''));
    pinyinNeedle.remove(QLatin1Char('-'));
    pinyinNeedle.remove(QChar(0x2019));
    bool pinyinQuery = pinyinNeedle.size() >= 3;
    for (const QChar ch : pinyinNeedle) {
        if (!((ch >= QLatin1Char('a') && ch <= QLatin1Char('z')) ||
              (ch >= QLatin1Char('0') && ch <= QLatin1Char('9')))) {
            pinyinQuery = false;
            break;
        }
    }
    const auto matches = [&needle](const QString& text) {
        return text.contains(needle, Qt::CaseInsensitive);
    };
    QSet<QString> seen;
    const auto add = [&results, &seen](const QString& kind, const QString& label, int year,
                                      const QString& subtitle,
                                      const QString& personKey = QString(),
                                      const QString& topicSlug = QString(),
                                      const QString& mapGroup = QString(), int mapIndex = -1) {
        if (label.isEmpty()) return;
        const QString key = kind + QLatin1Char('|') + label + QLatin1Char('|') + QString::number(year);
        if (mapIndex < 0) {
            if (seen.contains(key)) return;
            seen.insert(key);
        }
        QVariantMap result{
            {QStringLiteral("kind"), kind},
            {QStringLiteral("label"), label},
            {QStringLiteral("year"), year},
            {QStringLiteral("subtitle"), subtitle},
        };
        if (!personKey.isEmpty()) result.insert(QStringLiteral("personKey"), personKey);
        if (!topicSlug.isEmpty()) result.insert(QStringLiteral("topicSlug"), topicSlug);
        if (mapIndex >= 0) {
            result.insert(QStringLiteral("mapGroup"), mapGroup);
            result.insert(QStringLiteral("mapIndex"), mapIndex);
        }
        results.append(result);
    };
    const auto dynastyTitle = [this](const QString& key) {
        for (const QJsonValue& value : dynasties_) {
            const QJsonObject d = value.toObject();
            if (d.value(QStringLiteral("key")).toString() == key)
                return d.value(QStringLiteral("title")).toString();
        }
        return key;
    };
    const bool english = locale_ == QStringLiteral("en");
    const auto localized = [this, english](const QString& zh, const QString& en = QString()) {
        if (!english) return zh;
        if (!en.isEmpty()) return en;
        const QString translated =
            enLocale_.value(QStringLiteral("dict")).toObject().value(zh).toString();
        return translated.isEmpty() ? zh : translated;
    };
    const auto dynastyTitleEn = [this](const QString& key) {
        return enLocale_.value(QStringLiteral("dynasties"))
            .toObject()
            .value(key)
            .toObject()
            .value(QStringLiteral("name"))
            .toString();
    };
    const auto pinyinMatch = [this, pinyinQuery, &pinyinNeedle](const QString& text) {
        if (!pinyinQuery || text.isEmpty()) return false;
        const QString value = namePinyin_.value(text).toString();
        return !value.isEmpty() && value.contains(pinyinNeedle);
    };
    for (const QJsonValue& value : dynasties_) {
        const QJsonObject d = value.toObject();
        const QString title = d.value(QStringLiteral("title")).toString();
        const QJsonObject englishDynasty =
            enLocale_.value(QStringLiteral("dynasties"))
                .toObject()
                .value(d.value(QStringLiteral("key")).toString())
                .toObject();
        const QString titleEn = englishDynasty.value(QStringLiteral("name")).toString();
        if (!matches(title) && !matches(titleEn) && !pinyinMatch(title)) continue;
        int year = d.value(QStringLiteral("focusYear")).toInt(d.value(QStringLiteral("fromYear")).toInt());
        year = std::clamp(year, minYear_, maxYear_);
        const QString summary = english ? englishDynasty.value(QStringLiteral("desc")).toString()
                                        : d.value(QStringLiteral("summary")).toString();
        add(QStringLiteral("时期"), localized(title, titleEn), year, summary.left(48));
    }
    for (int eraIndex = 0; eraIndex < eraSpans_.size(); ++eraIndex) {
        const QJsonArray span = eraSpans_.at(eraIndex).toArray();
        if (span.size() < 4) continue;
        const QString eraName = span.at(1).toString();
        const QString ruler = span.at(3).toString();
        const QString rulerEn = span.at(4).toString();
        bool match = matches(eraName) || matches(ruler) || matches(rulerEn);
        if (!match && pinyinQuery && eraIndex < eraPinyin_.size()) {
            const QJsonObject pinyin = eraPinyin_.at(eraIndex).toObject();
            match = pinyin.value(QStringLiteral("era")).toString().contains(pinyinNeedle) ||
                    pinyin.value(QStringLiteral("ruler")).toString().contains(pinyinNeedle);
        }
        if (!match) continue;
        const int year = span.at(0).toInt();
        if (year < minYear_ || year > maxYear_) continue;
        add(QStringLiteral("年号"), localized(eraName, rulerEn), year, localized(ruler, rulerEn));
    }
    for (const QVariant& value : topicList_) {
        const QVariantMap topic = value.toMap();
        const QString title = topic.value(QStringLiteral("title")).toString();
        const QString titleEn = topic.value(QStringLiteral("titleEn")).toString();
        const QString category = topic.value(QStringLiteral("category")).toString();
        const QString categoryEn = topic.value(QStringLiteral("categoryEn")).toString();
        if (!matches(title) && !matches(titleEn) && !matches(category) && !matches(categoryEn) &&
            !pinyinMatch(title) && !pinyinMatch(category))
            continue;
        add(QStringLiteral("专题"), localized(title, titleEn), topic.value(QStringLiteral("year")).toInt(),
            localized(category, categoryEn),
            QString(), topic.value(QStringLiteral("slug")).toString());
    }
    for (const QJsonValue& value : polityProfiles_) {
        const QJsonObject profile = value.toObject();
        QStringList names;
        names << profile.value(QStringLiteral("zh")).toString()
              << profile.value(QStringLiteral("en")).toString();
        for (const QJsonValue& title : profile.value(QStringLiteral("titles")).toArray())
            names << title.toString();
        for (const QJsonValue& alias : profile.value(QStringLiteral("aliases")).toArray())
            names << alias.toString();
        bool match = false;
        for (const QString& name : names) {
            if (matches(name) || pinyinMatch(name)) {
                match = true;
                break;
            }
        }
        if (!match) continue;
        const int from = profile.value(QStringLiteral("from")).toInt(minYear_);
        const int to = profile.value(QStringLiteral("to")).toInt(maxYear_);
        if (from > maxYear_ || to < minYear_) continue;
        add(QStringLiteral("政权"),
            localized(profile.value(QStringLiteral("zh")).toString(),
                      profile.value(QStringLiteral("en")).toString()),
            std::clamp(from, minYear_, maxYear_),
            localized(profile.value(QStringLiteral("seatZh")).toString(),
                      profile.value(QStringLiteral("seatEn")).toString()));
    }
    for (const QJsonValue& value : personProfiles_) {
        const QJsonObject person = value.toObject();
        QStringList names;
        names << person.value(QStringLiteral("zh")).toString()
              << person.value(QStringLiteral("en")).toString()
              << person.value(QStringLiteral("courtesyZh")).toString()
              << person.value(QStringLiteral("courtesyEn")).toString();
        for (const QJsonValue& alias : person.value(QStringLiteral("aliases")).toArray())
            names << alias.toString();
        bool match = false;
        for (const QString& name : names) {
            if (matches(name) || pinyinMatch(name)) {
                match = true;
                break;
            }
        }
        if (!match) continue;
        const QJsonArray span = person.value(QStringLiteral("span")).toArray();
        const int year = span.size() >= 2
                             ? std::clamp(span.at(0).toInt(), minYear_, maxYear_)
                             : minYear_;
        QString personKey = person.value(QStringLiteral("journeyKey")).toString();
        if (personKey.isEmpty() &&
            (person.value(QStringLiteral("isStory")).toBool() ||
             person.value(QStringLiteral("isRelic")).toBool()))
            personKey = person.value(QStringLiteral("key")).toString();
        add(QStringLiteral("人物"),
            localized(person.value(QStringLiteral("zh")).toString(),
                      person.value(QStringLiteral("en")).toString()),
            year,
            localized(person.value(QStringLiteral("courtesyZh")).toString(),
                      person.value(QStringLiteral("courtesyEn")).toString()),
            personKey);
    }
    const auto events = milestones_.value("features").toArray();
    for (int i = 0; i < events.size(); ++i) {
        const auto p = events.at(i).toObject().value("properties").toObject();
        const QString headline = p.value(QStringLiteral("headline")).toString();
        const QString site = p.value(QStringLiteral("site")).toString();
        const auto [headlineEn, siteEn] = eventEnglish(p);
        bool match = matches(headline) || matches(site) || matches(headlineEn) || matches(siteEn) ||
                     matches(p.value("aliases").toString());
        if (!match && pinyinQuery) {
            for (const QJsonValue& key : p.value(QStringLiteral("pinyinKeys")).toArray()) {
                if (key.toString().contains(pinyinNeedle)) {
                    match = true;
                    break;
                }
            }
        }
        if (!match) continue;
        const int year = p.value("year").toInt();
        if (p.value("layer") == "battle") {
            const auto date = english ? QString::number(std::abs(year)) + (year < 0 ? " BCE" : " CE") : formatYear(year);
            add("战役", localized(headline, headlineEn), year, date + " · " + localized(site, siteEn), {}, {}, "milestone", i);
        } else {
            add("事件", localized(headline, headlineEn), year, localized(site, siteEn));
        }
    }
    QHash<QString, int> firstYears;
    for (const auto& value : dynasties_) {
        const auto period = value.toObject();
        firstYears.insert(period.value("key").toString(), period.value("fromYear").toInt());
    }
    const auto provinces = modernProvinceLabels_.value("features").toArray();
    for (int i = 0; i < provinces.size(); ++i) {
        const auto p = provinces.at(i).toObject().value("properties").toObject();
        if (!p.value("modernProvince").toBool()) continue;
        const auto title = p.value("title").toString();
        const auto nameEn = p.value("label_en").toString();
        if (!matches(title) && !matches(nameEn) && !matches(p.value("label").toString())) continue;
        add(QStringLiteral("现代省名"), localized(title, nameEn), dynastyKey_ == "prc" ? year_ : maxYear_,
            localized(QStringLiteral("现状地名参照"), QStringLiteral("Present-day reference")), {}, {}, "province", i);
    }
    const auto towns = settlements_.value("features").toArray();
    for (int i = 0; i < towns.size(); ++i) {
        const QJsonObject p = towns.at(i).toObject().value(QStringLiteral("properties")).toObject();
        const QString ancient = p.value(QStringLiteral("ancient")).toString();
        const QString modern = p.value(QStringLiteral("modern")).toString();
        const QString ancientEn = p.value(QStringLiteral("ancient_en")).toString();
        const QString modernEn = p.value(QStringLiteral("modern_en")).toString();
        const auto path = p.value("adminPath").toString();
        const bool byAdmin = !path.isEmpty() && (matches(path) || matches(QString(path).remove(" · ")) ||
                                                 matches(p.value("role").toString()) ||
                                                 matches(p.value("affiliation").toString()));
        const bool byName = matches(ancient) || matches(modern) || matches(ancientEn) || matches(modernEn)
                            || pinyinMatch(ancient) || pinyinMatch(modern);
        if (!byAdmin && !byName) continue;
        const QString dynastyKey = p.value(QStringLiteral("dynasty")).toString();
        if (p.value("modernReference").toBool()) {
            add(QStringLiteral("现代城市"), localized(modern, modernEn), dynastyKey_ == "prc" ? year_ : maxYear_,
                localized(QStringLiteral("现状地名参照"), QStringLiteral("Present-day reference")), {}, {}, "settlement", i);
            continue;
        }
        const int start = firstYears.value(dynastyKey, minYear_);
        int year = std::max(start, p.value("appear").toInt(p.value("from").toInt(start)));
        // A dated administrative annotation may split a single name into several segments.
        // Keep one ordinary name result and let administrative searches reach their own year.
        if (p.contains("recordStart")) {
            const int first = p.value("recordStart").toInt();
            const int last = p.value("recordEnd").toInt();
            const int target = first <= year_ && year_ <= last ? year_ : first;
            if (byName && needle != p.value("province").toString() && needle != p.value("commandery").toString()) {
                if (!visibleAtYear(p, target)) continue;
                year = target;
            } else if (visibleAtYear(p, year_)) year = year_;
        }
        const QString dynasty = localized(dynastyTitle(dynastyKey), dynastyTitleEn(dynastyKey));
        QString label = ancient;
        if (english) {
            label = ancientEn.isEmpty() ? ancient : ancientEn;
            if (!modernEn.isEmpty() && modernEn != ancientEn && modernEn != label)
                label += QStringLiteral(" (%1)").arg(modernEn);
        } else if (!modern.isEmpty() && modern != ancient) {
            label += QStringLiteral("（今 %1）").arg(modern);
        }
        const QString when = english ? QString::number(std::abs(year)) + (year < 0 ? " BCE" : " CE") : formatYear(year);
        add(QStringLiteral("古城"), label, year, (path.isEmpty() ? dynasty : path) + " · " + when, {}, {}, "settlement", i);
    }
    const auto passes = passes_.value("features").toArray();
    for (int i = 0; i < passes.size(); ++i) {
        const QJsonObject p = passes.at(i).toObject().value(QStringLiteral("properties")).toObject();
        const QString title = p.value(QStringLiteral("title")).toString();
        const QString titleEn = p.value(QStringLiteral("title_en")).toString();
        const QString modern = p.value(QStringLiteral("modern")).toString();
        const QString modernEn = p.value(QStringLiteral("modern_en")).toString();
        if (!matches(title) && !matches(modern) && !matches(titleEn) && !matches(modernEn) &&
            !pinyinMatch(title) && !pinyinMatch(modern))
            continue;
        const int year = p.value(QStringLiteral("appear")).toInt(minYear_);
        add(QStringLiteral("名关"), localized(title, titleEn), year, localized(modern, modernEn), {}, {}, "pass", i);
    }
    const auto routes = corridors_.value("features").toArray();
    for (int i = 0; i < routes.size(); ++i) {
        const auto p = routes.at(i).toObject().value("properties").toObject();
        const auto title = p.value("title").toString();
        const auto en = p.value("title_en").toString();
        if (!matches(title) && !matches(en) && !pinyinMatch(title) && !matches(p.value("via").toString()) &&
            !matches(p.value("aliases").toString())) continue;
        const int first = std::max(minYear_, p.value("from").toInt(p.value("appear").toInt(minYear_)));
        const int last = std::min(maxYear_, p.value("to").toInt(p.value("vanish").toInt(maxYear_ + 1) - 1));
        if (last < first || !corridorActive(p, first)) continue;
        const auto date = [english](int y) {
            return english ? QString::number(std::abs(y)) + (y < 0 ? " BCE" : " CE") : formatYear(y);
        };
        add(p.value("kind") == "wall" ? "长城" : "交通", localized(title, en), corridorActive(p, year_) ? year_ : first,
            date(first) + " — " + date(last), {}, {}, "corridor", i);
    }
    const auto searchWater = [&](const QJsonObject& source, const QString& group) {
        const auto features = source.value("features").toArray();
        for (int i = 0; i < features.size(); ++i) {
            const auto p = features.at(i).toObject().value("properties").toObject();
            const auto name = p.value("name").toString();
            const auto en = p.value("title_en").toString();
            if (!matches(name) && !matches(en) && !pinyinMatch(name) && !matches(p.value("via").toString()) &&
                !matches(p.value("label").toString()) && !pinyinMatch(p.value("label").toString())) continue;
            const int year = p.value("appear").toInt(year_);
            if (!visibleAtYear(p, year)) continue;
            add(QStringLiteral("水系"), localized(name, en), year, p.value("displayRange").toString(), {}, {}, group, i);
        }
    };
    searchWater(hydroRivers_, "river");
    searchWater(hydroLakes_, "lake");
    const auto sketches = evidence_.value("features").toArray();
    for (int i = 0; i < sketches.size(); ++i) {
        const auto p = sketches.at(i).toObject().value("properties").toObject();
        const auto title = p.value("title").toString();
        const auto en = p.value("title_en").toString();
        if (!matches(title) && !matches(en) && !matches(p.value("aliases").toString()) &&
            !matches(p.value("kind").toString()) && !matches(p.value("kind_en").toString()) &&
            !matches("史料示意") && !matches("Historical sketches")) continue;
        const int year = visibleAtYear(p, year_) ? year_ : p.value("appear").toInt();
        if (!year || !visibleAtYear(p, year)) continue;
        const auto date = english ? QString::number(std::abs(year)) + (year < 0 ? " BCE" : " CE") : formatYear(year);
        add("史料示意", localized(title, en), year, date + " · " + localized(p.value("kind").toString(),
            p.value("kind_en").toString()), {}, {}, "evidence", i);
    }
    for (const QJsonValue& value : snapshot_.value(QStringLiteral("features")).toArray()) {
        const QJsonObject p = value.toObject().value(QStringLiteral("properties")).toObject();
        const QString layer = p.value(QStringLiteral("layer")).toString();
        const QString title = p.value(QStringLiteral("title")).toString();
        const QString titleEn = p.value(QStringLiteral("title_en")).toString();
        if ((layer != QStringLiteral("polity") && layer != QStringLiteral("region") &&
             layer != QStringLiteral("prefecture")) ||
            (!matches(title) && !matches(titleEn) && !pinyinMatch(title)))
            continue;
        add(layer == QStringLiteral("polity")    ? QStringLiteral("政权")
            : layer == QStringLiteral("prefecture") ? QStringLiteral("州道")
                                                    : QStringLiteral("政区"),
            localized(title, titleEn), year_, this->dynastyTitle());
    }
    const auto categoryWeight = [](const QString& kind) {
        if (kind == QStringLiteral("时期")) return 55;
        if (kind == QStringLiteral("年号")) return 50;
        if (kind == QStringLiteral("政权")) return 45;
        if (kind == QStringLiteral("人物")) return 45;
        if (kind == QStringLiteral("专题")) return 40;
        if (kind == QStringLiteral("现代城市")) return 55;
        if (kind == QStringLiteral("现代省名")) return 53;
        if (kind == QStringLiteral("古城") || kind == QStringLiteral("名关")) return 50;
        if (kind == QStringLiteral("政区")) return 45;
        if (kind == QStringLiteral("州道")) return 43;
        if (kind == QStringLiteral("事件")) return 35;
        return 35;
    };
    const auto score = [this, &needle, &categoryWeight](const QVariantMap& result) {
        const QString label = result.value(QStringLiteral("label")).toString();
        const QString subtitle = result.value(QStringLiteral("subtitle")).toString();
        int matchScore = 0;
        if (label.compare(needle, Qt::CaseInsensitive) == 0) matchScore = 100;
        else if (label.startsWith(needle, Qt::CaseInsensitive)) matchScore = 80;
        else if (label.contains(needle, Qt::CaseInsensitive)) matchScore = 60;
        else if (subtitle.contains(needle, Qt::CaseInsensitive)) matchScore = 40;
        const auto group = result.value("mapGroup").toString();
        if ((group == "corridor" || group == "settlement") && result.value("year").toInt() == year_) matchScore += 5;
        return matchScore + categoryWeight(result.value(QStringLiteral("kind")).toString());
    };
    std::stable_sort(results.begin(), results.end(), [&score](const QVariant& a, const QVariant& b) {
        return score(a.toMap()) > score(b.toMap());
    });
    if (results.size() > limit) results = results.mid(0, limit);
    static const QHash<QString, QString> kindNames{
        {QStringLiteral("时期"), QStringLiteral("Period")},
        {QStringLiteral("年号"), QStringLiteral("Era")},
        {QStringLiteral("专题"), QStringLiteral("Topic")},
        {QStringLiteral("政权"), QStringLiteral("Polity")},
        {QStringLiteral("人物"), QStringLiteral("Person")},
        {QStringLiteral("事件"), QStringLiteral("Event")},
        {QStringLiteral("现代城市"), QStringLiteral("Modern city")},
        {QStringLiteral("现代省名"), QStringLiteral("Province")},
        {QStringLiteral("古城"), QStringLiteral("Ancient city")},
        {QStringLiteral("名关"), QStringLiteral("Pass")},
        {QStringLiteral("水系"), QStringLiteral("Water")},
        {QStringLiteral("交通"), QStringLiteral("Route")},
        {"战役", "Battle"}, {"长城", "Great Wall"}, {"史料示意", "Historical sketch"},
        {QStringLiteral("政区"), QStringLiteral("Region")},
        {QStringLiteral("州道"), QStringLiteral("Prefecture")},
    };
    for (QVariant& value : results) {
        QVariantMap result = value.toMap();
        result.insert(QStringLiteral("kindEn"),
                      kindNames.value(result.value(QStringLiteral("kind")).toString()));
        value = result;
    }
    return results;
}

void AtlasController::openNearestPlace(double latitude, double longitude) {
    double bestDistance = 1.2;
    QJsonObject bestFeature;
    const auto consider = [&](const QJsonObject& feature, bool checkDynasty) {
        const QJsonObject p = feature.value(QStringLiteral("properties")).toObject();
        if (checkDynasty && p.value(QStringLiteral("dynasty")).toString() != dynastyKey_) return;
        if (!visibleAtYear(p, year_)) return;
        const QJsonArray coordinates = feature.value(QStringLiteral("geometry"))
                                           .toObject()
                                           .value(QStringLiteral("coordinates"))
                                           .toArray();
        if (coordinates.size() != 2) return;
        const double dLon = (coordinates.at(0).toDouble() - longitude) * std::cos(latitude * kPi / 180.0);
        const double dLat = coordinates.at(1).toDouble() - latitude;
        const double distance = std::sqrt(dLon * dLon + dLat * dLat);
        if (distance < bestDistance) {
            bestDistance = distance;
            bestFeature = feature;
        }
    };
    for (const QJsonValue& value : settlements_.value(QStringLiteral("features")).toArray())
        consider(value.toObject(), true);
    for (const QJsonValue& value : passes_.value(QStringLiteral("features")).toArray())
        consider(value.toObject(), false);
    if (bestFeature.isEmpty()) return;

    const QVariantMap properties = bestFeature.value(QStringLiteral("properties")).toObject().toVariantMap();
    QVariantMap card = describeHit(properties);
    if (card.isEmpty()) return;
    card.insert(QStringLiteral("geometry"),
                bestFeature.value(QStringLiteral("geometry")).toObject().toVariantMap());
    selection_ = card;
    appendPlaceGenealogy(selection_);
    appendModernProvinces(selection_);
    rebuildSelectionBounds();
    emit selectionChanged();
    emit sourceUpdated(QStringLiteral("atlas-highlight"), sourceParams(highlightData(selection_)));
}

void AtlasController::openPlaceTraceAt(double latitude, double longitude) {
    if (!std::isfinite(latitude) || !std::isfinite(longitude) || std::abs(latitude) > 90.0) return;
    const bool english = locale_ == QStringLiteral("en");
    const auto text = [english](const QJsonObject& object, const QString& zh, const QString& en) {
        const QString value = object.value(english ? en : zh).toString();
        return value.isEmpty() && english ? object.value(zh).toString() : value;
    };

    QString province;
    for (const QJsonValue& value : modernProvinceAreas_.value(QStringLiteral("features")).toArray()) {
        const QJsonObject feature = value.toObject();
        const QJsonObject properties = feature.value(QStringLiteral("properties")).toObject();
        if (properties.value(QStringLiteral("maritime")).toBool()) continue;
        if (pointInPolygonGeometry(feature.value(QStringLiteral("geometry")).toObject(), longitude, latitude)) {
            province = properties.value(QStringLiteral("title")).toString();
            break;
        }
    }

    QJsonObject nearestCityLore;
    double nearestCityKm = std::numeric_limits<double>::max();
    for (const QJsonValue& value : cityLore_) {
        const QJsonObject lore = value.toObject();
        const QJsonArray coordinates = lore.value(QStringLiteral("coord")).toArray();
        if (coordinates.size() != 2) continue;
        const double km = haversineKm(latitude, longitude, coordinates.at(1).toDouble(), coordinates.at(0).toDouble());
        if (km < nearestCityKm) {
            nearestCityKm = km;
            nearestCityLore = lore;
        }
    }
    const QString modernCity = nearestCityKm <= 120.0 ? nearestCityLore.value(QStringLiteral("modern")).toString() : QString();
    QString heading = province;
    if (!modernCity.isEmpty()) heading += heading.isEmpty() ? modernCity : QStringLiteral(" · ") + modernCity;
    if (heading.isEmpty()) {
        double nearestKm = std::numeric_limits<double>::max();
        QJsonObject nearestGazetteer;
        for (const QJsonValue& value : placeGazetteer_) {
            const QJsonObject place = value.toObject();
            const QJsonArray coordinates = place.value(QStringLiteral("coord")).toArray();
            if (coordinates.size() != 2) continue;
            const double km = haversineKm(latitude, longitude, coordinates.at(1).toDouble(), coordinates.at(0).toDouble());
            if (km < nearestKm) {
                nearestKm = km;
                nearestGazetteer = place;
            }
        }
        heading = nearestKm <= 80.0 ? nearestGazetteer.value(QStringLiteral("modern")).toString() : QString();
    }
    if (heading.isEmpty()) heading = QStringLiteral("%1°N, %2°E").arg(latitude, 0, 'f', 2).arg(longitude, 0, 'f', 2);

    // Nearby landmark events, grouped by the dynasty they belong to.
    QHash<QString, QVariantList> eventsByDynasty;
    int totalEvents = 0;
    const auto sharesCjkBigram = [](const QString& left, const QString& right) {
        for (int i = 0; i + 1 < left.size(); ++i) {
            const QChar first = left.at(i);
            const QChar second = left.at(i + 1);
            if (first.unicode() >= 0x4e00 && first.unicode() <= 0x9fff &&
                second.unicode() >= 0x4e00 && second.unicode() <= 0x9fff &&
                right.contains(left.mid(i, 2))) {
                return true;
            }
        }
        return false;
    };
    const auto appendEvent = [&](const QString& key, int year, const QString& body,
                                 const QString& source) {
        if (body.isEmpty()) return;
        const QVariantList& list = eventsByDynasty[key];
        if (source != QStringLiteral("milestone")) {
            for (const QVariant& value : list) {
                const QVariantMap existing = value.toMap();
                const int existingYear = existing.value(QStringLiteral("year")).toInt();
                const QString oldText = existing.value(QStringLiteral("text")).toString();
                if (existing.value(QStringLiteral("source")).toString() == QStringLiteral("landmark")) {
                    if (existingYear == year &&
                        (oldText.contains(body) || body.contains(oldText) || sharesCjkBigram(oldText, body)))
                        return;
                } else if (std::abs(existingYear - year) <= 3 &&
                           (existingYear == year || sharesCjkBigram(oldText, body))) {
                    return;
                }
            }
        }
        eventsByDynasty[key].append(
            QVariantMap{{QStringLiteral("year"), year},
                        {QStringLiteral("text"), body},
                        {QStringLiteral("milestone"), true},
                        {QStringLiteral("source"), source}});
        ++totalEvents;
    };

    // Match the reference order: dynasty milestones first, then journey stops,
    // then curated landmark events. Landmark de-duplication uses the same
    // +/-3-year CJK-bigram rule as atlas_genealogy.js.
    for (const QJsonValue& value : milestones_.value(QStringLiteral("features")).toArray()) {
        const QJsonObject milestone = value.toObject();
        const QJsonObject properties = milestone.value(QStringLiteral("properties")).toObject();
        const QJsonArray coordinates = milestone.value(QStringLiteral("geometry"))
                                           .toObject()
                                           .value(QStringLiteral("coordinates"))
                                           .toArray();
        QList<QJsonArray> siteCoordinates;
        for (const QJsonValue& siteValue : properties.value(QStringLiteral("siteCoords")).toArray()) {
            const QJsonArray site = siteValue.toArray();
            if (site.size() == 2) siteCoordinates.append(site);
        }
        if (siteCoordinates.isEmpty() && coordinates.size() == 2) siteCoordinates.append(coordinates);
        bool near = false;
        for (const QJsonArray& site : siteCoordinates) {
            if (haversineKm(latitude, longitude, site.at(1).toDouble(), site.at(0).toDouble()) <= 28.0) {
                near = true;
                break;
            }
        }
        if (!near) continue;
        const QString body = english ? properties.value(QStringLiteral("headline_en")).toString()
                                     : properties.value(QStringLiteral("headline")).toString();
        appendEvent(properties.value(QStringLiteral("dynasty")).toString(),
                    properties.value(QStringLiteral("year")).toInt(), body, QStringLiteral("milestone"));
    }
    for (const QJsonValue& journeyValue : journeys_) {
        const QJsonObject journey = journeyValue.toObject();
        const QString journeyKey = journey.value(QStringLiteral("dynastyKey")).toString();
        const QString journeyName = english ? journey.value(QStringLiteral("shortEn")).toString()
                                            : journey.value(QStringLiteral("shortZh")).toString();
        for (const QJsonValue& stopValue : journey.value(QStringLiteral("stops")).toArray()) {
            const QJsonObject stop = stopValue.toObject();
            const QJsonArray coordinates = stop.value(QStringLiteral("coord")).toArray();
            if (coordinates.size() != 2) continue;
            if (haversineKm(latitude, longitude, coordinates.at(1).toDouble(), coordinates.at(0).toDouble()) > 45.0) continue;
            const QString stopTitle = english ? stop.value(QStringLiteral("titleEn")).toString()
                                              : stop.value(QStringLiteral("titleZh")).toString();
            if (stopTitle.isEmpty()) continue;
            const QString body = journeyName.isEmpty() ? stopTitle : journeyName + QStringLiteral("：") + stopTitle;
            appendEvent(journeyKey, stop.value(QStringLiteral("year")).toInt(), body, QStringLiteral("journey"));
        }
    }
    for (const QJsonValue& value : placeEvents_) {
        const QJsonObject event = value.toObject();
        const QJsonArray coordinates = event.value(QStringLiteral("coord")).toArray();
        if (coordinates.size() != 2) continue;
        if (haversineKm(latitude, longitude, coordinates.at(1).toDouble(), coordinates.at(0).toDouble()) > 45.0) continue;
        const QString body = english ? event.value(QStringLiteral("en")).toString() : event.value(QStringLiteral("zh")).toString();
        if (body.isEmpty()) continue;
        appendEvent(event.value(QStringLiteral("dynastyKey")).toString(),
                    event.value(QStringLiteral("year")).toInt(), body, QStringLiteral("landmark"));
    }
    for (auto& events : eventsByDynasty) {
        std::sort(events.begin(), events.end(), [](const QVariant& a, const QVariant& b) {
            return a.toMap().value(QStringLiteral("year")).toInt() < b.toMap().value(QStringLiteral("year")).toInt();
        });
    }

    QVariantList rows;
    int capitalCount = 0;
    for (const QJsonValue& dynastyValue : dynasties_) {
        const QJsonObject dynasty = dynastyValue.toObject();
        const QString key = dynasty.value(QStringLiteral("key")).toString();
        const bool isCurrent = key == dynastyKey_;
        const int focusYear = dynasty.value(QStringLiteral("focusYear")).toInt(
            dynasty.value(QStringLiteral("fromYear")).toInt());
        const int targetYear = isCurrent ? year_ : focusYear;
        QString dynastyTitle = dynasty.value(QStringLiteral("title")).toString();
        if (english) {
            const QString translated = enLocale_.value(QStringLiteral("dynasties"))
                                           .toObject()
                                           .value(key)
                                           .toObject()
                                           .value(QStringLiteral("name"))
                                           .toString();
            if (!translated.isEmpty()) dynastyTitle = translated;
        }

        QStringList adminNames;
        QStringList regionLabels;
        QStringList prefectureLabels;
        QString polityName;
        QString polityNameEn;
        if (key != QStringLiteral("prc")) {
            QJsonObject resolvedDynasty;
            QJsonObject phase;
            QString snapKey;
            if (resolveYear(targetYear, &resolvedDynasty, &phase, &snapKey)) {
                const QString path = dataDir_ + QStringLiteral("/snapshots/") + snapKey + QStringLiteral(".geojson");
                QFile snapshotFile(path);
                if (snapshotFile.open(QIODevice::ReadOnly)) {
                    const QJsonObject snapshot = QJsonDocument::fromJson(snapshotFile.readAll()).object();
                    const auto adminLabel = [&](const QJsonObject& properties) {
                        const QString title = properties.value(QStringLiteral("title")).toString();
                        if (english) {
                            const QString translated = properties.value(QStringLiteral("title_en")).toString();
                            return translated.isEmpty() ? title : translated;
                        }
                        QString label = title;
                        const QString category = properties.value(QStringLiteral("category")).toString();
                        if (!category.isEmpty() && !label.endsWith(category))
                            label += QStringLiteral("（") + category + QStringLiteral("）");
                        return label;
                    };
                    for (const QJsonValue& featureValue : snapshot.value(QStringLiteral("features")).toArray()) {
                        const QJsonObject feature = featureValue.toObject();
                        const QJsonObject properties = feature.value(QStringLiteral("properties")).toObject();
                        const QString layer = properties.value(QStringLiteral("layer")).toString();
                        const QString title = properties.value(QStringLiteral("title")).toString();
                        if (title.isEmpty()) continue;
                        if (!pointInPolygonGeometry(feature.value(QStringLiteral("geometry")).toObject(), longitude, latitude))
                            continue;
                        if (layer == QStringLiteral("region")) {
                            const QString label = adminLabel(properties);
                            if (!regionLabels.contains(label)) regionLabels.append(label);
                        } else if (layer == QStringLiteral("prefecture")) {
                            const QString label = adminLabel(properties);
                            if (!prefectureLabels.contains(label)) prefectureLabels.append(label);
                        } else if (layer == QStringLiteral("polity") && polityName.isEmpty()) {
                            polityName = title;
                            polityNameEn = properties.value(QStringLiteral("title_en")).toString();
                        }
                    }
                }
            }
        } else if (!province.isEmpty()) {
            adminNames.append(modernCity.isEmpty() ? province : province + QStringLiteral(" · ") + modernCity);
        }
        adminNames.append(regionLabels);
        for (const QString& label : prefectureLabels) {
            if (!adminNames.contains(label)) adminNames.append(label);
        }

        QJsonObject nearestSettlement;
        double nearestSettlementKm = std::numeric_limits<double>::max();
        for (const QJsonValue& settlementValue : settlements_.value(QStringLiteral("features")).toArray()) {
            const QJsonObject settlement = settlementValue.toObject();
            const QJsonObject properties = settlement.value(QStringLiteral("properties")).toObject();
            if (properties.value(QStringLiteral("dynasty")).toString() != key ||
                !visibleAtYear(properties, targetYear)) continue;
            const QJsonArray coordinates = settlement.value(QStringLiteral("geometry"))
                                               .toObject()
                                               .value(QStringLiteral("coordinates"))
                                               .toArray();
            if (coordinates.size() != 2) continue;
            const double km = haversineKm(latitude, longitude, coordinates.at(1).toDouble(), coordinates.at(0).toDouble());
            if (km < nearestSettlementKm) {
                nearestSettlementKm = km;
                nearestSettlement = settlement;
            }
        }
        QJsonObject nearProperties;
        if (!nearestSettlement.isEmpty() && nearestSettlementKm <= 180.0)
            nearProperties = nearestSettlement.value(QStringLiteral("properties")).toObject();

        const bool isCapital = !nearProperties.isEmpty() && nearestSettlementKm <= 38.0 &&
                               nearProperties.value(QStringLiteral("capital")).toBool();
        if (isCapital) ++capitalCount;
        const QString remark = nearProperties.value(QStringLiteral("remark")).toString();
        const bool shortRemark = !remark.isEmpty() && remark.size() <= 6;
        QString polityDisplay = english && !polityNameEn.isEmpty() ? polityNameEn : polityName;
        if (!polityName.isEmpty() && !dynastyTitle.endsWith(polityDisplay)) {
            const QString yearText = targetYear <= 0
                ? (english ? QStringLiteral("%1 BCE").arg(-targetYear) : QStringLiteral("前%1年").arg(-targetYear))
                : (english ? QString::number(targetYear) : QStringLiteral("%1年").arg(targetYear));
            polityDisplay = english ? QStringLiteral("%1 (%2)").arg(polityDisplay, yearText)
                                    : QStringLiteral("%1（%2）").arg(polityDisplay, yearText);
        }
        QString mainText;
        if (!adminNames.isEmpty()) mainText = adminNames.join(QStringLiteral(" · "));
        else if (!polityDisplay.isEmpty()) mainText = polityDisplay;
        else if (nearestSettlementKm < 0.01 && !nearProperties.value("adminPath").toString().isEmpty())
            mainText = nearProperties.value("adminPath").toString();
        else if (!historicalBoundaries()) mainText = english ? "No affiliation recorded here" : "此处未录隶属";
        else mainText = english ? QStringLiteral("Outside mapped territory") : QStringLiteral("（域外 / 未设郡县）");
        if (mainText.isEmpty()) mainText = heading;

        QStringList subParts;
        if (!polityName.isEmpty() && !adminNames.isEmpty())
            subParts << (english ? QStringLiteral("Under %1") : QStringLiteral("属 %1")).arg(polityDisplay);

        QString capitalLabel;
        if (isCapital) {
            if (english) capitalLabel = QStringLiteral("Capital");
            else if (shortRemark) capitalLabel = remark;
            else capitalLabel = (key == QStringLiteral("roc") || key == QStringLiteral("prc"))
                                    ? QStringLiteral("首都") : QStringLiteral("王朝都城");
        }
        if (!nearProperties.isEmpty()) {
            const QString nearCity = text(nearProperties, QStringLiteral("ancient"), QStringLiteral("ancient_en"));
            if (!nearCity.isEmpty()) {
                const bool isModern = key == QStringLiteral("roc") || key == QStringLiteral("prc");
                if (nearestSettlementKm < 25.0) {
                    subParts << (isModern
                                     ? (english ? QStringLiteral("Modern city: ") : QStringLiteral("现代城市："))
                                     : (english ? QStringLiteral("Ancient city: ") : QStringLiteral("古城：")))
                                    + nearCity;
                } else {
                    const QString dist = QStringLiteral("%1 km").arg(qRound(nearestSettlementKm));
                    subParts << (isModern
                                     ? (english ? QStringLiteral("Nearby city: %1 (%2)").arg(nearCity, dist)
                                                : QStringLiteral("邻近城市：%1（%2）").arg(nearCity, dist))
                                     : (english ? QStringLiteral("Nearby ancient city: %1 (%2)").arg(nearCity, dist)
                                                : QStringLiteral("邻近古城：%1（%2）").arg(nearCity, dist)));
                }
                const bool capUsedRemark = isCapital && !english && shortRemark;
                if (nearestSettlementKm < 25.0 && !remark.isEmpty() && !capUsedRemark)
                    subParts << remark;
            }
        }

        QVariantMap row;
        row.insert(QStringLiteral("key"), key);
        row.insert(QStringLiteral("dynasty"), dynastyTitle);
        row.insert(QStringLiteral("focusYear"), focusYear);
        row.insert(QStringLiteral("mainText"), mainText);
        row.insert(QStringLiteral("subText"), subParts.join(QStringLiteral(" · ")));
        row.insert(QStringLiteral("capitalLabel"), capitalLabel);
        row.insert(QStringLiteral("isCurrent"), isCurrent);
        row.insert(QStringLiteral("events"), eventsByDynasty.value(key));
        rows.append(row);
    }

    QStringList subParts;
    if (capitalCount > 0) {
        subParts << (english ? QStringLiteral("Capital in %1 mapped eras").arg(capitalCount)
                             : QStringLiteral("图中 %1 朝建都").arg(capitalCount));
    }
    const QJsonObject lore = nearestCityKm <= 120.0 ? nearestCityLore : QJsonObject{};
    QString tag = english ? lore.value(QStringLiteral("tagEn")).toString() : lore.value(QStringLiteral("tagZh")).toString();
    QString description = english ? lore.value(QStringLiteral("descEn")).toString() : lore.value(QStringLiteral("descZh")).toString();

    placeTrace_ = QVariantMap{
        {QStringLiteral("heading"), heading},
        {QStringLiteral("subtitle"), subParts.join(QStringLiteral(" · "))},
        {QStringLiteral("tag"), tag},
        {QStringLiteral("description"), description},
        {QStringLiteral("totalEvents"), totalEvents},
        {QStringLiteral("latitude"), latitude},
        {QStringLiteral("longitude"), longitude},
        {QStringLiteral("rows"), rows},
    };
    placeTraceActive_ = true;
    emit placeTraceChanged();
}

void AtlasController::openPlaceTraceFromSelection() {
    if (selection_.isEmpty()) return;
    double latitude = 0.0;
    double longitude = 0.0;
    bool hasPoint = false;
    const QVariantMap geometry = selection_.value(QStringLiteral("geometry")).toMap();
    if (geometry.value(QStringLiteral("type")).toString() == QStringLiteral("Point")) {
        const QVariantList coordinates = geometry.value(QStringLiteral("coordinates")).toList();
        if (coordinates.size() == 2) {
            longitude = coordinates.at(0).toDouble();
            latitude = coordinates.at(1).toDouble();
            hasPoint = true;
        }
    }
    if (!hasPoint && !selectionBounds_.isEmpty()) {
        longitude = (selectionBounds_.value(QStringLiteral("west")).toDouble() +
                     selectionBounds_.value(QStringLiteral("east")).toDouble()) * 0.5;
        latitude = (selectionBounds_.value(QStringLiteral("south")).toDouble() +
                    selectionBounds_.value(QStringLiteral("north")).toDouble()) * 0.5;
        hasPoint = true;
    }
    if (hasPoint) openPlaceTraceAt(latitude, longitude);
}

void AtlasController::closePlaceTrace() {
    if (!placeTraceActive_) return;
    placeTraceActive_ = false;
    placeTrace_.clear();
    emit placeTraceChanged();
}

void AtlasController::refreshPlaceTrace() {
    if (!placeTraceActive_ || placeTrace_.isEmpty()) return;
    const double latitude = placeTrace_.value(QStringLiteral("latitude")).toDouble();
    const double longitude = placeTrace_.value(QStringLiteral("longitude")).toDouble();
    openPlaceTraceAt(latitude, longitude);
}

QJsonObject AtlasController::personSession(const QString& key) const {
    QJsonObject profile;
    for (const QJsonValue& value : personProfiles_) {
        const QJsonObject candidate = value.toObject();
        if (candidate.value(QStringLiteral("key")).toString() == key) {
            profile = candidate;
            break;
        }
    }
    QJsonObject journey;
    for (const QJsonValue& value : journeys_) {
        const QJsonObject candidate = value.toObject();
        if (candidate.value(QStringLiteral("key")).toString() == key) {
            journey = candidate;
            break;
        }
    }
    QJsonArray stops;
    QString kind;
    QString kindEn;
    QString title;
    QString titleEn;
    QString subtitle;
    QString subtitleEn;
    QString description;
    QString descriptionEn;
    QString color = QStringLiteral("#8c3a2a");
    if (!journey.isEmpty()) {
        kind = QStringLiteral("人物行迹");
        kindEn = QStringLiteral("Person journey");
        stops = journey.value(QStringLiteral("stops")).toArray();
        title = journey.value(QStringLiteral("titleZh")).toString();
        titleEn = journey.value(QStringLiteral("titleEn")).toString();
        subtitle = journey.value(QStringLiteral("spanZh")).toString();
        subtitleEn = journey.value(QStringLiteral("spanEn")).toString();
        description = journey.value(QStringLiteral("shortZh")).toString();
        descriptionEn = journey.value(QStringLiteral("shortEn")).toString();
        const QString journeyColor = journey.value(QStringLiteral("color")).toString();
        if (!journeyColor.isEmpty()) color = journeyColor;
    } else if (!profile.isEmpty() && !profile.value(QStringLiteral("stops")).toArray().isEmpty()) {
        kind = profile.value(QStringLiteral("isRelic")).toBool() ? QStringLiteral("国器流转")
             : profile.value(QStringLiteral("isStory")).toBool() ? QStringLiteral("事件沙盘")
                                                               : QStringLiteral("人物行迹");
        kindEn = profile.value(QStringLiteral("isRelic")).toBool() ? QStringLiteral("Relic provenance")
               : profile.value(QStringLiteral("isStory")).toBool() ? QStringLiteral("Event storyline")
                                                                  : QStringLiteral("Person journey");
        stops = profile.value(QStringLiteral("stops")).toArray();
        title = profile.value(QStringLiteral("zh")).toString();
        titleEn = profile.value(QStringLiteral("en")).toString();
        subtitle = profile.value(QStringLiteral("courtesyZh")).toString();
        subtitleEn = profile.value(QStringLiteral("courtesyEn")).toString();
        description = profile.value(QStringLiteral("descZh")).toString();
        descriptionEn = profile.value(QStringLiteral("descEn")).toString();
    }
    if (stops.isEmpty()) return {};
    if (description.isEmpty() && !profile.isEmpty())
        description = profile.value(QStringLiteral("descZh")).toString();
    if (descriptionEn.isEmpty() && !profile.isEmpty())
        descriptionEn = profile.value(QStringLiteral("descEn")).toString();
    QJsonArray camps;
    for (const QJsonValue& campValue : profile.value(QStringLiteral("camps")).toArray())
        camps.append(campValue);
    return QJsonObject{
        {QStringLiteral("key"), key},
        {QStringLiteral("kind"), kind},
        {QStringLiteral("kindEn"), kindEn},
        {QStringLiteral("title"), title},
        {QStringLiteral("titleEn"), titleEn},
        {QStringLiteral("subtitle"), subtitle},
        {QStringLiteral("subtitleEn"), subtitleEn},
        {QStringLiteral("description"), description},
        {QStringLiteral("descriptionEn"), descriptionEn},
        {QStringLiteral("color"), color},
        {QStringLiteral("camps"), camps},
        {QStringLiteral("stops"), stops},
    };
}

void AtlasController::refreshPersonCompare() {
    personCompare_.clear();
    for (const QJsonValue& value : comparePeople_) {
        const QJsonObject session = value.toObject();
        const QJsonArray stops = session.value(QStringLiteral("stops")).toArray();
        const QPair<int, int> sessionSpan = stopSpan(stops);
        int currentIndex = stops.isEmpty() ? -1 : 0;
        for (int i = 0; i < stops.size(); ++i) {
            const QJsonValue stopYear = stops.at(i).toObject().value(QStringLiteral("year"));
            if (stopYear.isDouble() && stopYear.toInt() <= year_) currentIndex = i;
        }
        QJsonObject currentStop;
        if (currentIndex >= 0) currentStop = stops.at(currentIndex).toObject();
        QString stopTitle = currentStop.value(QStringLiteral("titleZh")).toString();
        if (stopTitle.isEmpty()) stopTitle = currentStop.value(QStringLiteral("ancientZh")).toString();
        QString stopTitleEn = currentStop.value(QStringLiteral("titleEn")).toString();
        if (stopTitleEn.isEmpty()) stopTitleEn = currentStop.value(QStringLiteral("ancientEn")).toString();
        QStringList shared;
        for (const QJsonValue& currentValue : personStops_) {
            const QJsonObject current = currentValue.toObject();
            const QString currentName = current.value(QStringLiteral("ancientZh")).toString();
            for (const QJsonValue& stopValue : stops) {
                const QJsonObject stop = stopValue.toObject();
                if (!sameStop(current, stop)) continue;
                const QString stopName = stop.value("ancientZh").toString();
                const QString label = stopName.isEmpty() ? currentName : stopName;
                if (!label.isEmpty() && !shared.contains(label)) shared << label;
                break;
            }
        }
        personCompare_.append(QVariantMap{
            {QStringLiteral("key"), session.value(QStringLiteral("key")).toString()},
            {QStringLiteral("title"), session.value(QStringLiteral("title")).toString()},
            {QStringLiteral("titleEn"), session.value(QStringLiteral("titleEn")).toString()},
            {QStringLiteral("subtitle"), session.value(QStringLiteral("subtitle")).toString()},
            {QStringLiteral("subtitleEn"), session.value(QStringLiteral("subtitleEn")).toString()},
            {QStringLiteral("color"), session.value(QStringLiteral("color")).toString()},
            {QStringLiteral("stopTitle"), stopTitle},
            {QStringLiteral("stopTitleEn"), stopTitleEn},
            {QStringLiteral("stopYear"), currentStop.value(QStringLiteral("year")).toInt()},
            {"singleYear", sessionSpan.first == sessionSpan.second && stops.size() > 1},
            {QStringLiteral("spanStart"), sessionSpan.first},
            {QStringLiteral("spanEnd"), sessionSpan.second},
            {QStringLiteral("shared"), shared},
        });
    }
}

int AtlasController::personRangeStart() const {
    if (!personActive_) return minYear_;
    const QVariant startValue = personInfo_.value(QStringLiteral("spanStart"));
    int start = startValue.isValid() ? startValue.toInt() : minYear_;
    for (const QVariant& value : personCompare_) {
        const QVariant spanValue = value.toMap().value(QStringLiteral("spanStart"));
        const int candidate = spanValue.isValid() ? spanValue.toInt() : start;
        start = std::min(start, candidate);
    }
    return start;
}

int AtlasController::personRangeEnd() const {
    if (!personActive_) return maxYear_;
    const QVariant endValue = personInfo_.value(QStringLiteral("spanEnd"));
    int end = endValue.isValid() ? endValue.toInt() : maxYear_;
    for (const QVariant& value : personCompare_) {
        const QVariant spanValue = value.toMap().value(QStringLiteral("spanEnd"));
        const int candidate = spanValue.isValid() ? spanValue.toInt() : end;
        end = std::max(end, candidate);
    }
    return end;
}

void AtlasController::beginComparePerson() {
    if (!personActive_) return;
    if (!compareAdding_ && comparePeople_.size() >= 2) return;
    compareAdding_ = !compareAdding_;
    emit personChanged();
}

void AtlasController::addComparePerson(const QString& key) {
    if (!personActive_) {
        openPerson(key);
        return;
    }
    if (key.isEmpty() || key == personInfo_.value(QStringLiteral("key")).toString()) return;
    for (const QJsonValue& value : comparePeople_) {
        if (value.toObject().value(QStringLiteral("key")).toString() == key) return;
    }
    if (comparePeople_.size() >= 2) {
        compareAdding_ = false;
        emit personChanged();
        return;
    }
    const QJsonObject session = personSession(key);
    if (session.isEmpty()) return;
    comparePeople_.append(session);
    compareAdding_ = false;
    refreshPersonCompare();
    updatePersonOverlay();
    emit personChanged();
}

void AtlasController::removeComparePerson(const QString& key) {
    QJsonArray remaining;
    bool removed = false;
    for (const QJsonValue& value : comparePeople_) {
        if (value.toObject().value(QStringLiteral("key")).toString() == key) {
            removed = true;
            continue;
        }
        remaining.append(value);
    }
    if (!removed) return;
    comparePeople_ = remaining;
    refreshPersonCompare();
    updatePersonOverlay();
    emit personChanged();
}

QVariantMap AtlasController::personStop() const {
    if (personStopIndex_ < 0 || personStopIndex_ >= personStops_.size()) return {};
    return personStops_.at(personStopIndex_).toObject().toVariantMap();
}

void AtlasController::openPerson(const QString& key, int stopIndex) {
    QJsonObject profile;
    for (const QJsonValue& value : personProfiles_) {
        const QJsonObject candidate = value.toObject();
        if (candidate.value(QStringLiteral("key")).toString() == key) {
            profile = candidate;
            break;
        }
    }
    QJsonObject journey;
    for (const QJsonValue& value : journeys_) {
        const QJsonObject candidate = value.toObject();
        if (candidate.value(QStringLiteral("key")).toString() == key) {
            journey = candidate;
            break;
        }
    }

    QJsonArray stops;
    QString kind;
    QString kindEn;
    QString title;
    QString titleEn;
    QString subtitle;
    QString subtitleEn;
    QString description;
    QString descriptionEn;
    QString color = QStringLiteral("#8c3a2a");
    if (!journey.isEmpty()) {
        kind = QStringLiteral("人物行迹");
        kindEn = QStringLiteral("Person journey");
        stops = journey.value(QStringLiteral("stops")).toArray();
        title = journey.value(QStringLiteral("titleZh")).toString();
        titleEn = journey.value(QStringLiteral("titleEn")).toString();
        subtitle = journey.value(QStringLiteral("spanZh")).toString();
        subtitleEn = journey.value(QStringLiteral("spanEn")).toString();
        description = journey.value(QStringLiteral("shortZh")).toString();
        descriptionEn = journey.value(QStringLiteral("shortEn")).toString();
        const QString journeyColor = journey.value(QStringLiteral("color")).toString();
        if (!journeyColor.isEmpty()) color = journeyColor;
    } else if (!profile.isEmpty() && !profile.value(QStringLiteral("stops")).toArray().isEmpty()) {
        kind = profile.value(QStringLiteral("isRelic")).toBool() ? QStringLiteral("国器流转")
             : profile.value(QStringLiteral("isStory")).toBool() ? QStringLiteral("事件沙盘")
                                                               : QStringLiteral("人物行迹");
        kindEn = profile.value(QStringLiteral("isRelic")).toBool() ? QStringLiteral("Relic provenance")
               : profile.value(QStringLiteral("isStory")).toBool() ? QStringLiteral("Event storyline")
                                                                  : QStringLiteral("Person journey");
        stops = profile.value(QStringLiteral("stops")).toArray();
        title = profile.value(QStringLiteral("zh")).toString();
        titleEn = profile.value(QStringLiteral("en")).toString();
        subtitle = profile.value(QStringLiteral("courtesyZh")).toString();
        subtitleEn = profile.value(QStringLiteral("courtesyEn")).toString();
        description = profile.value(QStringLiteral("descZh")).toString();
        descriptionEn = profile.value(QStringLiteral("descEn")).toString();
    }
    if (stops.isEmpty()) return;
    if (description.isEmpty() && !profile.isEmpty())
        description = profile.value(QStringLiteral("descZh")).toString();
    if (descriptionEn.isEmpty() && !profile.isEmpty())
        descriptionEn = profile.value(QStringLiteral("descEn")).toString();

    stopPersonPlayback();
    stopPlayback();
    closePlaceTrace();
    clearSelection();
    clearHover();
    comparePeople_ = QJsonArray{};
    compareAdding_ = false;
    refreshPersonCompare();
    personStops_ = stops;
    personStopIndex_ = (stopIndex >= 0 && stopIndex < stops.size()) ? stopIndex : 0;
    personActive_ = true;
    QVariantList camps;
    for (const QJsonValue& campValue : profile.value(QStringLiteral("camps")).toArray())
        camps.append(campValue.toObject().toVariantMap());
    const QPair<int, int> personSpan = stopSpan(stops);
    personInfo_ = QVariantMap{
        {QStringLiteral("kind"), kind},
        {QStringLiteral("kindEn"), kindEn},
        {QStringLiteral("key"), key},
        {QStringLiteral("title"), title},
        {QStringLiteral("titleEn"), titleEn},
        {QStringLiteral("subtitle"), subtitle},
        {QStringLiteral("subtitleEn"), subtitleEn},
        {QStringLiteral("description"), description},
        {QStringLiteral("descriptionEn"), descriptionEn},
        {QStringLiteral("color"), color},
        {QStringLiteral("camps"), camps},
        {QStringLiteral("spanStart"), personSpan.first},
        {QStringLiteral("spanEnd"), personSpan.second},
    };
    const int stopYear = stops.at(personStopIndex_).toObject().value(QStringLiteral("year")).toInt(year_);
    applyYear(stopYear);
    updatePersonOverlay();
    emit personChanged();
}

void AtlasController::stepPerson(int direction) {
    stopPersonPlayback();
    stepPersonInternal(direction);
}

void AtlasController::stepPersonInternal(int direction) {
    if (!personActive_ || personStops_.isEmpty()) return;
    const int next = std::clamp(personStopIndex_ + direction, 0, static_cast<int>(personStops_.size()) - 1);
    if (next == personStopIndex_) return;
    stopPlayback();
    personStopIndex_ = next;
    const int stopYear = personStops_.at(personStopIndex_).toObject().value(QStringLiteral("year")).toInt(year_);
    applyYear(stopYear);
    updatePersonOverlay();
    emit personChanged();
}

void AtlasController::closePerson() {
    if (!personActive_) return;
    stopPersonPlayback();
    personActive_ = false;
    personStopIndex_ = -1;
    personStops_ = QJsonArray{};
    comparePeople_ = QJsonArray{};
    compareAdding_ = false;
    refreshPersonCompare();
    personInfo_.clear();
    updatePersonOverlay();
    emit personChanged();
}

QJsonObject AtlasController::personOverlayData() const {
    if (!personActive_ || personStops_.isEmpty()) return emptyCollection();
    QJsonArray features;
    QJsonArray routeCoordinates;
    // Only one caption per named point, even when two journeys share a town.
    QMultiHash<QString, QJsonArray> captions;
    if (layerVisibility_.value("history-settlement-labels", true)) {
        for (const auto& v : yearSources_.value("atlas-settlements").value("features").toArray()) {
            const auto town = v.toObject();
            captions.insert(town["properties"]["label"].toString(), town["geometry"]["coordinates"].toArray());
        }
    }
    const auto stopCaption = [&captions](const QJsonObject& stop, const QJsonArray& point) -> QJsonValue {
        const auto name = stop["ancientZh"].toString();
        if (!offlineCaption(name) || captions.contains(name, point)) return QJsonValue::Undefined;
        captions.insert(name, point);
        return name;
    };
    const auto isSharedStop = [this](const QJsonObject& stop) {
        for (const auto& current : personStops_)
            if (sameStop(current.toObject(), stop)) return true;
        return false;
    };
    for (int i = 0; i < personStops_.size(); ++i) {
        const auto value = personStops_.at(i);
        const QJsonArray coord = value.toObject().value(QStringLiteral("coord")).toArray();
        if (coord.size() == 2) routeCoordinates.append(coord);
        if (coord.size() != 2) continue;
        const QJsonObject stop = value.toObject();
        QString stopColor = personInfo_.value(QStringLiteral("color")).toString();
        const QString campKey = stop.value(QStringLiteral("camp")).toString();
        for (const QVariant& campValue : personInfo_.value(QStringLiteral("camps")).toList()) {
            const QVariantMap camp = campValue.toMap();
            if (!campKey.isEmpty() && camp.value(QStringLiteral("key")).toString() == campKey) {
                stopColor = camp.value(QStringLiteral("color")).toString();
                break;
            }
        }
        features.append(QJsonObject{
            {QStringLiteral("type"), QStringLiteral("Feature")},
            {QStringLiteral("geometry"),
             QJsonObject{{QStringLiteral("type"), QStringLiteral("Point")},
                         {QStringLiteral("coordinates"), coord}}},
            {QStringLiteral("properties"),
             QJsonObject{
                 {QStringLiteral("kind"), QStringLiteral("stop")},
                 {QStringLiteral("title"), stop.value(QStringLiteral("titleZh")).toString()},
                 {"label", stopCaption(stop, coord)},
                 {QStringLiteral("year"), stop.value(QStringLiteral("year")).toInt()},
                 {QStringLiteral("active"), i == personStopIndex_},
                 {"current", i == personStopIndex_},
                 {QStringLiteral("color"), stopColor},
             }},
        });
    }
    if (routeCoordinates.size() >= 2) {
        features.append(QJsonObject{
            {QStringLiteral("type"), QStringLiteral("Feature")},
            {QStringLiteral("geometry"),
             QJsonObject{{QStringLiteral("type"), QStringLiteral("LineString")},
                         {QStringLiteral("coordinates"), routeCoordinates}}},
            {QStringLiteral("properties"),
             QJsonObject{{QStringLiteral("kind"), QStringLiteral("route")},
                         {QStringLiteral("color"), personInfo_.value(QStringLiteral("color")).toString()}}},
        });
    }
    QSet<QString> sharedNames;
    QJsonArray sharedCoordinates;
    for (const QJsonValue& sessionValue : comparePeople_) {
        const QJsonObject session = sessionValue.toObject();
        const QJsonArray stops = session.value(QStringLiteral("stops")).toArray();
        const QString compareColor = session.value(QStringLiteral("color")).toString();
        QJsonArray compareCoordinates;
        int compareIndex = stops.isEmpty() ? -1 : 0;
        for (int i = 0; i < stops.size(); ++i) {
            const QJsonValue stopYear = stops.at(i).toObject().value(QStringLiteral("year"));
            if (stopYear.isDouble() && stopYear.toInt() <= year_) compareIndex = i;
        }
        for (int stopIndex = 0; stopIndex < stops.size(); ++stopIndex) {
            const QJsonValue stopValue = stops.at(stopIndex);
            const QJsonObject stop = stopValue.toObject();
            const QJsonArray coord = stop.value(QStringLiteral("coord")).toArray();
            if (coord.size() == 2) compareCoordinates.append(coord);
            if (coord.size() == 2 && isSharedStop(stop)) {
                const QString sharedTitle = stop.value(QStringLiteral("ancientZh")).toString();
                if (!sharedNames.contains(sharedTitle)) {
                    sharedNames.insert(sharedTitle);
                    sharedCoordinates.append(coord);
                    features.append(QJsonObject{
                        {QStringLiteral("type"), QStringLiteral("Feature")},
                        {QStringLiteral("geometry"),
                         QJsonObject{{QStringLiteral("type"), QStringLiteral("Point")},
                                     {QStringLiteral("coordinates"), coord}}},
                        {QStringLiteral("properties"),
                         QJsonObject{{QStringLiteral("kind"), QStringLiteral("shared")},
                                     {QStringLiteral("title"), sharedTitle}}},
                    });
                }
            }
            if (coord.size() != 2) continue;
            features.append(QJsonObject{
                {QStringLiteral("type"), QStringLiteral("Feature")},
                {QStringLiteral("geometry"),
                 QJsonObject{{QStringLiteral("type"), QStringLiteral("Point")},
                             {QStringLiteral("coordinates"), coord}}},
                {QStringLiteral("properties"),
                 QJsonObject{
                     {QStringLiteral("kind"), QStringLiteral("stop")},
                     {QStringLiteral("title"), stop.value(QStringLiteral("titleZh")).toString()},
                     {QStringLiteral("year"), stop.value(QStringLiteral("year")).toInt()},
                     {"label", stopCaption(stop, coord)},
                     {QStringLiteral("active"), stopIndex == compareIndex},
                     {QStringLiteral("color"), compareColor},
                 }},
            });
        }
        if (compareCoordinates.size() >= 2) {
            features.append(QJsonObject{
                {QStringLiteral("type"), QStringLiteral("Feature")},
                {QStringLiteral("geometry"),
                 QJsonObject{{QStringLiteral("type"), QStringLiteral("LineString")},
                             {QStringLiteral("coordinates"), compareCoordinates}}},
                {QStringLiteral("properties"),
                 QJsonObject{{QStringLiteral("kind"), QStringLiteral("route")},
                             {QStringLiteral("color"), compareColor}}},
            });
        }
    }
    if (sharedCoordinates.size() >= 2) {
        features.append(QJsonObject{
            {QStringLiteral("type"), QStringLiteral("Feature")},
            {QStringLiteral("geometry"),
             QJsonObject{{QStringLiteral("type"), QStringLiteral("LineString")},
                         {QStringLiteral("coordinates"), sharedCoordinates}}},
            {QStringLiteral("properties"),
             QJsonObject{{QStringLiteral("kind"), QStringLiteral("shared-route")}}},
        });
    }
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("FeatureCollection")},
                       {QStringLiteral("features"), features}};
}

void AtlasController::updatePersonOverlay() {
    emit sourceUpdated(QStringLiteral("atlas-person-overlay"), sourceParams(personOverlayData()));
}

QJsonObject AtlasController::topicOverlayData() const {
    if (!topicActive_ || topicPlaces_.isEmpty()) return emptyCollection();
    QJsonArray features;
    QJsonArray routeCoordinates;
    for (const QJsonValue& value : topicPlaces_) {
        const QJsonObject place = value.toObject();
        const QJsonArray coord = place.value(QStringLiteral("coord")).toArray();
        if (coord.size() != 2) continue;
        routeCoordinates.append(coord);
        features.append(QJsonObject{
            {QStringLiteral("type"), QStringLiteral("Feature")},
            {QStringLiteral("geometry"),
             QJsonObject{{QStringLiteral("type"), QStringLiteral("Point")},
                         {QStringLiteral("coordinates"), coord}}},
            {QStringLiteral("properties"),
             QJsonObject{{QStringLiteral("kind"), QStringLiteral("stop")},
                         {QStringLiteral("title"), place.value(QStringLiteral("name")).toString()}}},
        });
    }
    if (routeCoordinates.size() >= 2) {
        features.append(QJsonObject{
            {QStringLiteral("type"), QStringLiteral("Feature")},
            {QStringLiteral("geometry"),
             QJsonObject{{QStringLiteral("type"), QStringLiteral("LineString")},
                         {QStringLiteral("coordinates"), routeCoordinates}}},
            {QStringLiteral("properties"),
             QJsonObject{{QStringLiteral("kind"), QStringLiteral("route")}}},
        });
    }
    return QJsonObject{{QStringLiteral("type"), QStringLiteral("FeatureCollection")},
                       {QStringLiteral("features"), features}};
}

void AtlasController::updateTopicOverlay() {
    emit sourceUpdated(QStringLiteral("atlas-topic-overlay"), sourceParams(topicOverlayData()));
}

void AtlasController::startPersonPlayback() {
    if (personPlaying_ || !personActive_ || personStops_.isEmpty()) return;
    if (personStopIndex_ >= static_cast<int>(personStops_.size()) - 1) {
        personStopIndex_ = 0;
        const int stopYear = personStops_.at(personStopIndex_).toObject().value(QStringLiteral("year")).toInt(year_);
        applyYear(stopYear);
        updatePersonOverlay();
        emit personChanged();
    }
    personPlaying_ = true;
    updatePersonTimer();
    personTimer_->start();
    emit personPlayingChanged();
}

void AtlasController::stopPersonPlayback() {
    if (personTimer_) personTimer_->stop();
    if (personPlaying_) {
        personPlaying_ = false;
        emit personPlayingChanged();
    }
}

void AtlasController::togglePersonPlayback() {
    if (personPlaying_) stopPersonPlayback();
    else startPersonPlayback();
}

void AtlasController::updatePersonTimer() {
    if (!personTimer_) return;
    const double speed = playSpeed_ > 0 ? playSpeed_ : 1.0;
    personTimer_->setInterval(std::max(150, static_cast<int>(std::lround(2600.0 / speed))));
}

void AtlasController::personPlayTick() {
    if (!personPlaying_) return;
    if (personStopIndex_ >= static_cast<int>(personStops_.size()) - 1) {
        stopPersonPlayback();
        return;
    }
    stepPersonInternal(1);
}

QVariantMap AtlasController::quizQuestion() const {
    return quizQuestion_.toVariantMap();
}

int AtlasController::dailyBestScore() const {
    return readDailyBestScore();
}

QString AtlasController::quizResultTitle() const {
    if (locale_ == QStringLiteral("en")) {
        if (quizScore_ >= 90) return QStringLiteral("Grand Historian · Master of the Realm");
        if (quizScore_ >= 70) return QStringLiteral("Director of Prefectures · Historical Geographer");
        if (quizScore_ >= 40) return QStringLiteral("Prefectural Aide · Conversant Past & Present");
        return QStringLiteral("Wandering Traveler · Keep Exploring");
    }
    if (quizScore_ >= 90) return QStringLiteral("舆图宗师");
    if (quizScore_ >= 70) return QStringLiteral("青史行家");
    if (quizScore_ >= 40) return QStringLiteral("初窥门径");
    return QStringLiteral("继续游历");
}

void AtlasController::startQuiz(const QString& mode) {
    beginQuiz(mode, false, QRandomGenerator::global()->generate());
}

void AtlasController::startDailyQuiz() {
    const QDate date = QDate::currentDate();
    const QString mode = (date.dayOfYear() % 2 == 0) ? QStringLiteral("date")
                                                     : QStringLiteral("locate");
    const quint32 seed = qHash(date.toString(QStringLiteral("yyyyMMdd")) + QLatin1Char(':') + mode);
    beginQuiz(mode, true, seed);
}

void AtlasController::beginQuiz(const QString& mode, bool daily, quint32 seed) {
    stopPersonPlayback();
    stopPlayback();
    quizDaily_ = daily;
    quizSeed_ = seed;
    quizMode_ = mode == QStringLiteral("date") ? QStringLiteral("date") : QStringLiteral("locate");
    buildQuizQuestions(quizMode_);
    quizIndex_ = quizQuestions_.isEmpty() ? -1 : 0;
    quizQuestion_ = quizQuestions_.isEmpty() ? QJsonObject{} : quizQuestions_.at(0).toObject();
    quizScore_ = 0;
    quizAnswered_ = false;
    quizFinished_ = false;
    quizFeedback_.clear();
    quizFeedbackEn_.clear();
    quizTitle_.clear();
    quizActive_ = !quizQuestions_.isEmpty();
    emit quizChanged();
}

void AtlasController::buildQuizQuestions(const QString& mode) {
    quizQuestions_ = QJsonArray{};
    QRandomGenerator rng(quizSeed_);
    const auto shuffle = [&rng](QJsonArray& values) {
        const int n = static_cast<int>(values.size());
        for (int i = n - 1; i > 0; --i) {
            const int j = rng.bounded(i + 1);
            const QJsonValue value = values.at(i);
            values[i] = values.at(j);
            values[j] = value;
        }
    };
    if (mode == QStringLiteral("locate")) {
        QJsonArray candidates;
        QSet<QString> seen;
        const auto collect = [&](bool allDynasties) {
            for (const QJsonValue& value : settlements_.value(QStringLiteral("features")).toArray()) {
                const QJsonObject feature = value.toObject();
                const QJsonObject p = feature.value(QStringLiteral("properties")).toObject();
                if (!allDynasties && p.value(QStringLiteral("dynasty")).toString() != dynastyKey_) continue;
                if (!visibleAtYear(p, year_)) continue;
                const QString ancient = p.value(QStringLiteral("ancient")).toString();
                const QString modern = p.value(QStringLiteral("modern")).toString();
                const QJsonArray coord = feature.value(QStringLiteral("geometry"))
                                             .toObject()
                                             .value(QStringLiteral("coordinates"))
                                             .toArray();
                if (ancient.isEmpty() || coord.size() != 2) continue;
                const QString key = ancient + QLatin1Char('|') + modern;
                if (seen.contains(key)) continue;
                seen.insert(key);
                candidates.append(QJsonObject{{QStringLiteral("ancient"), ancient},
                                              {QStringLiteral("modern"), modern},
                                              {QStringLiteral("ancientEn"),
                                               p.value(QStringLiteral("ancient_en")).toString()},
                                              {QStringLiteral("modernEn"),
                                               p.value(QStringLiteral("modern_en")).toString()},
                                              {QStringLiteral("coord"), coord}});
            }
        };
        collect(false);
        if (candidates.size() < 5) collect(true);
        shuffle(candidates);
        for (int i = 0; i < std::min(5, static_cast<int>(candidates.size())); ++i) {
            const QJsonObject candidate = candidates.at(i).toObject();
            const QString ancient = candidate.value(QStringLiteral("ancient")).toString();
            const QString modern = candidate.value(QStringLiteral("modern")).toString();
            const QString ancientEn = candidate.value(QStringLiteral("ancientEn")).toString();
            const QString modernEn = candidate.value(QStringLiteral("modernEn")).toString();
            quizQuestions_.append(QJsonObject{
                {QStringLiteral("kind"), QStringLiteral("locate")},
                {QStringLiteral("prompt"),
                 QStringLiteral("请在地图上找到「%1」%2")
                     .arg(ancient, modern.isEmpty() ? QString() : QStringLiteral("（今 %1）").arg(modern))},
                {QStringLiteral("answer"), ancient},
                {QStringLiteral("modern"), modern},
                {QStringLiteral("promptEn"),
                 QStringLiteral("Click the map to find %1%2")
                     .arg(ancientEn.isEmpty() ? ancient : ancientEn,
                          modernEn.isEmpty() ? QString()
                                             : QStringLiteral(" (%1)").arg(modernEn))},
                {QStringLiteral("modernEn"), modernEn},
                {QStringLiteral("coord"), candidate.value(QStringLiteral("coord"))},
                {QStringLiteral("options"), QJsonArray{}},
            });
        }
        return;
    }

    QJsonArray events;
    for (const QJsonValue& value : milestones_.value(QStringLiteral("features")).toArray()) {
        const QJsonObject p = value.toObject().value(QStringLiteral("properties")).toObject();
        const QString headline = p.value(QStringLiteral("headline")).toString();
        const QString dynasty = p.value(QStringLiteral("dynasty")).toString();
        if (headline.isEmpty() || dynasty.isEmpty() || dynasty == dynastyKey_) continue;
        events.append(QJsonObject{{QStringLiteral("headline"), headline},
                                  {QStringLiteral("headlineEn"), eventEnglish(p).first},
                                  {QStringLiteral("dynasty"), dynasty}});
    }
    shuffle(events);
    QStringList titles;
    QHash<QString, QString> titleEnglish;
    for (const QJsonValue& value : dynasties_) {
        const QJsonObject d = value.toObject();
        if (d.value(QStringLiteral("key")).toString() == QStringLiteral("prc")) continue;
        const QString title = d.value(QStringLiteral("title")).toString();
        if (!title.isEmpty()) {
            titles << title;
            const QString englishTitle =
                enLocale_.value(QStringLiteral("dynasties"))
                    .toObject()
                    .value(d.value(QStringLiteral("key")).toString())
                    .toObject()
                    .value(QStringLiteral("name"))
                    .toString();
            titleEnglish.insert(title, englishTitle.isEmpty() ? title : englishTitle);
        }
    }
    for (int i = 0; i < std::min(5, static_cast<int>(events.size())); ++i) {
        const QJsonObject event = events.at(i).toObject();
        const QString dynastyKey = event.value(QStringLiteral("dynasty")).toString();
        QString correct;
        for (const QJsonValue& value : dynasties_) {
            const QJsonObject d = value.toObject();
            if (d.value(QStringLiteral("key")).toString() == dynastyKey)
                correct = d.value(QStringLiteral("title")).toString();
        }
        if (correct.isEmpty()) continue;
        QStringList others;
        for (const QString& title : titles) {
            if (title != correct) others << title;
        }
        while (others.size() > 1) {
            const int index = rng.bounded(others.size());
            others.removeAt(index);
            if (others.size() <= 3) break;
        }
        QJsonArray options{correct};
        for (const QString& title : others) options.append(title);
        shuffle(options);
        QJsonArray optionsEn;
        for (const QJsonValue& option : options)
            optionsEn.append(titleEnglish.value(option.toString(), option.toString()));
        quizQuestions_.append(QJsonObject{
            {QStringLiteral("kind"), QStringLiteral("date")},
            {QStringLiteral("prompt"),
             QStringLiteral("「%1」属于哪个时期？").arg(event.value(QStringLiteral("headline")).toString())},
            {QStringLiteral("promptEn"),
             QStringLiteral("Which period does \"%1\" belong to?")
                 .arg(event.value(QStringLiteral("headlineEn")).toString().isEmpty()
                          ? event.value(QStringLiteral("headline")).toString()
                          : event.value(QStringLiteral("headlineEn")).toString())},
            {QStringLiteral("options"), options},
            {QStringLiteral("optionsEn"), optionsEn},
            {QStringLiteral("correct"), correct},
            {QStringLiteral("correctEn"), titleEnglish.value(correct, correct)},
            {QStringLiteral("dynasty"), dynastyKey},
        });
    }
}

void AtlasController::submitQuizGuess(double latitude, double longitude) {
    if (!quizActive_ || quizFinished_ || quizAnswered_ || quizMode_ != QStringLiteral("locate")) return;
    const QJsonArray target = quizQuestion_.value(QStringLiteral("coord")).toArray();
    if (target.size() != 2) return;
    const double targetLon = target.at(0).toDouble();
    const double targetLat = target.at(1).toDouble();
    const double distance = haversineKm(latitude, longitude, targetLat, targetLon);
    int points = 0;
    if (distance <= 80.0) points = 20;
    else if (distance <= 200.0) points = 16;
    else if (distance <= 400.0) points = 10;
    quizScore_ += points;
    quizAnswered_ = true;
    quizFeedback_ = QStringLiteral("距离约 %1 公里，得 %2 分；正确位置：%3")
                        .arg(qRound(distance))
                        .arg(points)
                        .arg(quizQuestion_.value(QStringLiteral("modern")).toString());
    const QString modernEn = quizQuestion_.value(QStringLiteral("modernEn")).toString();
    quizFeedbackEn_ = QStringLiteral("About %1 km away, +%2 points; correct location: %3")
                          .arg(qRound(distance))
                          .arg(points)
                          .arg(modernEn.isEmpty() ? quizQuestion_.value(QStringLiteral("modern")).toString()
                                                  : modernEn);
    emit quizChanged();
}

void AtlasController::answerQuizOption(int option) {
    if (!quizActive_ || quizFinished_ || quizAnswered_ || quizMode_ != QStringLiteral("date")) return;
    const QJsonArray options = quizQuestion_.value(QStringLiteral("options")).toArray();
    if (option < 0 || option >= options.size()) return;
    const QString selected = options.at(option).toString();
    const QString correct = quizQuestion_.value(QStringLiteral("correct")).toString();
    const bool right = selected == correct;
    if (right) quizScore_ += 20;
    quizFeedback_ = right ? QStringLiteral("回答正确，得 20 分。")
                          : QStringLiteral("回答错误，正确答案：%1。").arg(correct);
    quizFeedbackEn_ = right
                          ? QStringLiteral("Correct, +20 points.")
                          : QStringLiteral("Incorrect. Correct answer: %1.")
                                .arg(quizQuestion_.value(QStringLiteral("correctEn")).toString().isEmpty()
                                         ? correct
                                         : quizQuestion_.value(QStringLiteral("correctEn")).toString());
    quizAnswered_ = true;
    emit quizChanged();
}

void AtlasController::nextQuizQuestion() {
    if (!quizActive_ || !quizAnswered_ || quizFinished_) return;
    if (quizIndex_ + 1 < quizQuestions_.size()) {
        ++quizIndex_;
        quizQuestion_ = quizQuestions_.at(quizIndex_).toObject();
        quizAnswered_ = false;
        quizFeedback_.clear();
        quizFeedbackEn_.clear();
        emit quizChanged();
        return;
    }
    quizFinished_ = true;
    quizTitle_ = quizResultTitle();
    if (quizDaily_) writeDailyBestScore(quizScore_);
    emit quizChanged();
}

void AtlasController::closeQuiz() {
    if (!quizActive_) return;
    quizActive_ = false;
    quizFinished_ = false;
    quizAnswered_ = false;
    quizQuestions_ = QJsonArray{};
    quizQuestion_ = QJsonObject{};
    quizFeedback_.clear();
    quizFeedbackEn_.clear();
    quizTitle_.clear();
    quizIndex_ = -1;
    quizScore_ = 0;
    quizDaily_ = false;
    quizSeed_ = 0;
    emit quizChanged();
}

void AtlasController::rebuildTopicList() {
    topicList_.clear();
    for (const QJsonValue& value : topics_) {
        const QJsonObject topic = value.toObject();
        QString yearText;
        const QJsonValue yearValue =
            topic.value(QStringLiteral("inspectQuery")).toObject().value(QStringLiteral("year"));
        if (yearValue.isString()) yearText = yearValue.toString();
        else if (yearValue.isDouble()) yearText = QString::number(yearValue.toInt());
        const QString firstYear = yearText.section(QLatin1Char(','), 0, 0).trimmed();
        bool ok = false;
        int year = firstYear.toInt(&ok);
        if (!ok) {
            const QString mapQuery = topic.value(QStringLiteral("mapQuery")).toString();
            const int index = mapQuery.indexOf(QStringLiteral("year="));
            if (index >= 0) {
                QString fromQuery = mapQuery.mid(index + 5);
                fromQuery = fromQuery.section(QLatin1Char('&'), 0, 0).section(QLatin1Char(','), 0, 0);
                year = fromQuery.toInt(&ok);
            }
        }
        if (!ok) year = year_;
        topicList_.append(QVariantMap{
            {QStringLiteral("slug"), topic.value(QStringLiteral("slug")).toString()},
            {QStringLiteral("category"), topic.value(QStringLiteral("categoryZh")).toString()},
            {QStringLiteral("categoryEn"), topic.value(QStringLiteral("categoryEn")).toString()},
            {QStringLiteral("title"), topic.value(QStringLiteral("titleZh")).toString()},
            {QStringLiteral("titleEn"), topic.value(QStringLiteral("titleEn")).toString()},
            {QStringLiteral("short"), topic.value(QStringLiteral("shortZh")).toString()},
            {QStringLiteral("year"), std::clamp(year, minYear_, maxYear_)},
        });
    }
    emit topicListChanged();
}

void AtlasController::openTopic(const QString& slug) {
    for (const QJsonValue& value : topics_) {
        const QJsonObject topic = value.toObject();
        if (topic.value(QStringLiteral("slug")).toString() != slug) continue;
        QString yearText;
        const QJsonValue yearValue =
            topic.value(QStringLiteral("inspectQuery")).toObject().value(QStringLiteral("year"));
        if (yearValue.isString()) yearText = yearValue.toString();
        else if (yearValue.isDouble()) yearText = QString::number(yearValue.toInt());
        bool ok = false;
        int year = yearText.section(QLatin1Char(','), 0, 0).trimmed().toInt(&ok);
        if (!ok) year = year_;
        QJsonArray places;
        const QString placeText =
            topic.value(QStringLiteral("inspectQuery")).toObject().value(QStringLiteral("place")).toString();
        for (const QString& rawName : placeText.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString name = rawName.trimmed();
            if (name.isEmpty()) continue;
            QJsonArray coord;
            QString modern;
            for (const QJsonValue& placeValue : placeGazetteer_) {
                const QJsonObject place = placeValue.toObject();
                bool matched = place.value(QStringLiteral("name")).toString() == name;
                for (const QJsonValue& alias : place.value(QStringLiteral("aliases")).toArray()) {
                    if (alias.toString() == name) matched = true;
                }
                if (!matched) continue;
                coord = place.value(QStringLiteral("coord")).toArray();
                modern = place.value(QStringLiteral("modern")).toString();
                break;
            }
            if (coord.size() != 2) {
                for (const QJsonValue& placeValue : cityLore_) {
                    const QJsonObject place = placeValue.toObject();
                    const QString cityModern = place.value(QStringLiteral("modern")).toString();
                    if (cityModern != name && !cityModern.contains(name)) continue;
                    coord = place.value(QStringLiteral("coord")).toArray();
                    modern = cityModern;
                    break;
                }
            }
            if (coord.size() != 2) continue;
            const QString nameEn =
                enLocale_.value(QStringLiteral("dict")).toObject().value(name).toString();
            const QString modernEn =
                enLocale_.value(QStringLiteral("dict")).toObject().value(modern).toString();
            places.append(QJsonObject{{QStringLiteral("name"), name},
                                      {QStringLiteral("nameEn"), nameEn},
                                      {QStringLiteral("modern"), modern},
                                      {QStringLiteral("modernEn"), modernEn},
                                      {QStringLiteral("coord"), coord}});
        }
        topicPlaces_ = places;
        QVariantMap placeBounds;
        if (!places.isEmpty()) {
            bool hasBounds = false;
            double west = 0.0, south = 0.0, east = 0.0, north = 0.0;
            for (const QJsonValue& placeValue : places) {
                const QJsonArray coord = placeValue.toObject().value(QStringLiteral("coord")).toArray();
                if (coord.size() != 2) continue;
                const double lon = coord.at(0).toDouble();
                const double lat = coord.at(1).toDouble();
                if (!hasBounds) {
                    west = east = lon;
                    south = north = lat;
                    hasBounds = true;
                } else {
                    west = std::min(west, lon);
                    east = std::max(east, lon);
                    south = std::min(south, lat);
                    north = std::max(north, lat);
                }
            }
            if (hasBounds) {
                placeBounds = QVariantMap{{QStringLiteral("west"), west},
                                          {QStringLiteral("south"), south},
                                          {QStringLiteral("east"), east},
                                          {QStringLiteral("north"), north}};
            }
        }
        topicInfo_ = QVariantMap{
            {QStringLiteral("slug"), slug},
            {QStringLiteral("category"), topic.value(QStringLiteral("categoryZh")).toString()},
            {QStringLiteral("categoryEn"), topic.value(QStringLiteral("categoryEn")).toString()},
            {QStringLiteral("title"), topic.value(QStringLiteral("titleZh")).toString()},
            {QStringLiteral("titleEn"), topic.value(QStringLiteral("titleEn")).toString()},
            {QStringLiteral("short"), topic.value(QStringLiteral("shortZh")).toString()},
            {QStringLiteral("poem"), topic.value(QStringLiteral("poemQuote")).toString()},
            {QStringLiteral("poemAuthor"), topic.value(QStringLiteral("poemAuthor")).toString()},
            {QStringLiteral("summary"), topic.value(QStringLiteral("summaryZh")).toString()},
            {QStringLiteral("summaryEn"), topic.value(QStringLiteral("summaryEn")).toString()},
            {QStringLiteral("mapQuery"), topic.value(QStringLiteral("mapQuery")).toString()},
            {QStringLiteral("year"), std::clamp(year, minYear_, maxYear_)},
            {QStringLiteral("keywords"), topic.value(QStringLiteral("keywords")).toArray().toVariantList()},
            {QStringLiteral("relatedSlugs"),
             topic.value(QStringLiteral("relatedSlugs")).toArray().toVariantList()},
            {QStringLiteral("places"), places.toVariantList()},
            {QStringLiteral("placeBounds"), placeBounds},
        };
        topicActive_ = true;
        updateTopicOverlay();
        emit topicChanged();
        return;
    }
}

void AtlasController::closeTopic() {
    if (!topicActive_) return;
    topicActive_ = false;
    topicInfo_.clear();
    topicPlaces_ = QJsonArray{};
    updateTopicOverlay();
    emit topicChanged();
}

bool AtlasController::ttsAvailable() const {
#ifdef MAPNATIVE_HISTORY_HAVE_TTS
    return speech_ != nullptr;
#else
    return false;
#endif
}

void AtlasController::speakCurrent() {
#ifdef MAPNATIVE_HISTORY_HAVE_TTS
    if (!speech_) return;
    QString text;
    if (personActive_) {
        const QVariantMap stop = personStop();
        QString title = stop.value(QStringLiteral("titleZh")).toString();
        if (title.isEmpty()) title = stop.value(QStringLiteral("ancientZh")).toString();
        text = title + QStringLiteral("。") + stop.value(QStringLiteral("descZh")).toString();
    } else if (topicActive_) {
        text = topicInfo_.value(QStringLiteral("title")).toString() + QStringLiteral("。") +
               topicInfo_.value(QStringLiteral("summary")).toString();
    } else if (quizActive_) {
        text = quizQuestion_.value(QStringLiteral("prompt")).toString();
    } else if (!selection_.isEmpty()) {
        text = selection_.value(QStringLiteral("title")).toString() + QStringLiteral("。") +
               selection_.value(QStringLiteral("body")).toString();
    } else {
        text = dynastyTitle_ + QStringLiteral("。") + dynastySummary_;
    }
    if (text.trimmed().isEmpty()) return;
    speech_->stop();
    speech_->say(text);
#endif
}

void AtlasController::stopSpeaking() {
#ifdef MAPNATIVE_HISTORY_HAVE_TTS
    if (speech_) speech_->stop();
#endif
}

QString AtlasController::shareText() const {
    if (quizActive_ && quizFinished_) {
        return QStringLiteral("江山时序 · 舆图小试（%1）：%2/100，称号「%3」。")
            .arg(quizMode_ == QStringLiteral("date") ? QStringLiteral("看图断代")
                                                    : QStringLiteral("舆图寻址"))
            .arg(quizScore_)
            .arg(quizTitle_);
    }
    if (personActive_) {
        const QVariantMap stop = personStop();
        const QString stopTitle = stop.value(QStringLiteral("titleZh")).toString().isEmpty()
                                      ? stop.value(QStringLiteral("ancientZh")).toString()
                                      : stop.value(QStringLiteral("titleZh")).toString();
        return QStringLiteral("我在江山时序随「%1」行至「%2」。")
            .arg(personInfo_.value(QStringLiteral("title")).toString(), stopTitle);
    }
    if (topicActive_) {
        return QStringLiteral("我在江山时序读到专题《%1》。")
            .arg(topicInfo_.value(QStringLiteral("title")).toString());
    }
    return QStringLiteral("江山时序 · %1 · %2 · %3").arg(yearLabel(), dynastyTitle_, eraLabel_);
}

bool AtlasController::copyShareText() {
    if (!QGuiApplication::clipboard()) return false;
    QGuiApplication::clipboard()->setText(shareText());
    return true;
}

QUrl AtlasController::nextPosterFileUrl() {
#ifdef Q_OS_IOS
    QString directory = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
#else
    QString directory = qEnvironmentVariable(MAPNATIVE_ENV_KEY(HISTORY_POSTER_DIR));
    if (directory.isEmpty())
        directory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
#endif
    if (directory.isEmpty()) directory = QDir::tempPath();
    QDir().mkpath(directory);
    const QString stem = QStringLiteral("jiangshan-poster-") +
                         QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
    QString path = QDir(directory).filePath(stem + QStringLiteral(".png"));
    int suffix = 1;
    while (QFileInfo::exists(path)) {
        path = QDir(directory).filePath(stem + QStringLiteral("-") + QString::number(suffix++) +
                                        QStringLiteral(".png"));
    }
    lastPosterPath_ = path;
    emit posterChanged();
    return QUrl::fromLocalFile(path);
}

void AtlasController::setLocale(const QString& locale) {
    const QString next = locale == QStringLiteral("en") ? QStringLiteral("en") : QStringLiteral("zh");
    if (next == locale_) return;
    locale_ = next;
    rebuildLegend();
    if (quizFinished_) quizTitle_ = quizResultTitle();
    emit localeChanged();
    emit yearChanged();
    if (quizActive_) emit quizChanged();
}

void AtlasController::toggleLocale() {
    setLocale(locale_ == QStringLiteral("en") ? QStringLiteral("zh") : QStringLiteral("en"));
}

QJsonObject AtlasController::snapshotFeature(const QString& layer, const QString& title) const {
    for (const QJsonValue& value : snapshot_.value(QStringLiteral("features")).toArray()) {
        const QJsonObject feature = value.toObject();
        const QJsonObject p = feature.value(QStringLiteral("properties")).toObject();
        if (p.value(QStringLiteral("layer")).toString() == layer &&
            p.value(QStringLiteral("title")).toString() == title) {
            return feature;
        }
    }
    return {};
}

void AtlasController::hoverLegend(const QString& title) {
    const QJsonObject feature = snapshotFeature(QStringLiteral("polity"), title);
    if (feature.isEmpty()) return;
    const QVariantMap properties = feature.value(QStringLiteral("properties")).toObject().toVariantMap();
    QVariantMap card = describeHit(properties);
    if (card.isEmpty()) return;
    card.insert(QStringLiteral("geometry"),
                feature.value(QStringLiteral("geometry")).toObject().toVariantMap());
    hoverInfo_ = card;
    emit hoverInfoChanged();
    emit sourceUpdated(QStringLiteral("atlas-hover-highlight"), sourceParams(highlightData(hoverInfo_)));
}

void AtlasController::selectLegend(const QString& title) {
    const QJsonObject feature = snapshotFeature(QStringLiteral("polity"), title);
    if (feature.isEmpty()) return;
    const QVariantMap properties = feature.value(QStringLiteral("properties")).toObject().toVariantMap();
    QVariantMap card = describeHit(properties);
    if (card.isEmpty()) return;
    card.insert(QStringLiteral("geometry"),
                feature.value(QStringLiteral("geometry")).toObject().toVariantMap());
    selection_ = card;
    rebuildSelectionBounds();
    emit selectionChanged();
    emit sourceUpdated(QStringLiteral("atlas-highlight"), sourceParams(highlightData(selection_)));
}

static QVariantMap featureBounds(const QJsonObject& collection,
                                 const std::function<bool(const QJsonObject&)>& include) {
    double west = 180.0, south = 90.0, east = -180.0, north = -90.0;
    const std::function<void(const QJsonValue&)> visit = [&](const QJsonValue& value) {
        if (!value.isArray()) return;
        const QJsonArray array = value.toArray();
        if (array.size() >= 2 && array.at(0).isDouble() && array.at(1).isDouble()) {
            const double lon = array.at(0).toDouble();
            const double lat = array.at(1).toDouble();
            west = std::min(west, lon);
            east = std::max(east, lon);
            south = std::min(south, lat);
            north = std::max(north, lat);
            return;
        }
        for (const QJsonValue& child : array) visit(child);
    };
    for (const QJsonValue& value : collection.value(QStringLiteral("features")).toArray()) {
        const auto feature = value.toObject();
        if (include(feature.value(QStringLiteral("properties")).toObject()))
            visit(feature.value(QStringLiteral("geometry")).toObject().value(QStringLiteral("coordinates")));
    }
    if (east < west) return {};
    return {{QStringLiteral("west"), west}, {QStringLiteral("south"), south},
            {QStringLiteral("east"), east}, {QStringLiteral("north"), north}};
}

QVariantMap AtlasController::personBounds() const {
    return featureBounds(personOverlayData(), [](const QJsonObject&) { return true; });
}

QStringList AtlasController::affiliationLayers() const {
    QStringList ids;
    for (const auto& key : manifest_.value("seatColors").toObject().keys())
        ids << "history-seat-town-" + key << "history-seat-capital-" + key;
    return ids;
}

QVariantMap AtlasController::legendBounds(const QString& group) const {
    if (group.startsWith("seats/")) {
        const auto name = group.mid(6);
        return featureBounds(settlements_, [this, &name](const QJsonObject& p) {
            return p.value("dynasty") == dynastyKey_ && visibleAtYear(p, year_) && p.value("affiliation") == name;
        });
    }
    if (group == "phase" && !historicalBoundaries()) {
        const auto bbox = snapshot_.value("bbox").toArray();
        if (bbox.size() == 4) return {{"west", bbox[0].toDouble()}, {"south", bbox[1].toDouble()},
                                     {"east", bbox[2].toDouble()}, {"north", bbox[3].toDouble()}};
    }
    if (group == QStringLiteral("passes")) {
        return featureBounds(passes_, [this](const QJsonObject& p) { return visibleAtYear(p, year_); });
    }
    const bool neighbors = group == QStringLiteral("neighbors");
    return featureBounds(snapshot_, [neighbors](const QJsonObject& p) {
        return p.value(QStringLiteral("layer")) == QStringLiteral("polity") &&
               (p.value(QStringLiteral("role")) == QStringLiteral("neighbor")) == neighbors;
    });
}

QVariantMap AtlasController::corridorBounds(const QString& group) const {
    return featureBounds(corridors_, [this, &group](const QJsonObject& p) {
        return corridorActive(p, year_) && corridorGroupForProperties(p) == group;
    });
}

void AtlasController::refreshCorridorSources() {
    const auto routes = corridorsForYear(year_);
    const auto update = [this](const QString& id, const QJsonObject& data) {
        yearSources_.insert(id, data);
        emit sourceUpdated(id, sourceParams(data));
    };
    update("atlas-corridors", routes);
    update("atlas-corridor-labels", corridorLabels(routes));
    update("atlas-corridors-focus", corridorFocus_.isEmpty() ? emptyCollection() : routes);
}

void AtlasController::toggleCorridorFocus(const QString& group) {
    if (group.isEmpty()) return;
    if (placeTraceActive_) closePlaceTrace();
    if (corridorFocus_ == group) {
        clearCorridorFocus();
        return;
    }

    const auto bounds = corridorBounds(group);
    if (bounds.isEmpty()) return;
    corridorFocus_ = group;
    corridorFocusBounds_ = bounds;
    setLayerGroupVisible(QStringLiteral("corridors"), true);
    refreshCorridorSources();
    emit corridorFocusChanged();
    rebuildLegend();
}

void AtlasController::clearCorridorFocus() {
    if (corridorFocus_.isEmpty()) return;
    corridorFocus_.clear();
    corridorFocusBounds_.clear();
    refreshCorridorSources();
    emit corridorFocusChanged();
    rebuildLegend();
}
