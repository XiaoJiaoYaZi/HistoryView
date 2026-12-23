#include <mapnative/util/environment.hpp>
#include "atlas_controller.hpp"

#include "mapitem.hpp"
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest>
#include <functional>

class SettlementTest final : public QObject {
    Q_OBJECT

    QTemporaryDir dir;

private slots:
    void initTestCase() {
        QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
        QVERIFY(dir.isValid());
        const QDir demo(qEnvironmentVariable(MAPNATIVE_ENV_KEY(HISTORY_DATA)));
        for (const auto& name : {"content", "layers", "snapshots"}) {
            QVERIFY(QDir(dir.path()).mkdir(name));
            const auto folder = QDir(demo.filePath(name));
            for (const auto& file : folder.entryList(QDir::Files)) {
                if (file == "settlements.geojson") continue;
                QVERIFY(QFile::copy(folder.filePath(file), dir.filePath(QString(name) + '/' + file)));
            }
        }
        for (const auto& name : {"manifest.json", "dynasties.json"})
            QVERIFY(QFile::copy(demo.filePath(name), dir.filePath(name)));
        QFile manifest(dir.filePath("manifest.json"));
        QVERIFY(manifest.open(QIODevice::ReadOnly));
        auto settings = QJsonDocument::fromJson(manifest.readAll()).object();
        manifest.close();
        settings.insert("seatColors", QJsonObject{{"青岛邦", "#226699"}});
        QVERIFY(manifest.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(manifest.write(QJsonDocument(settings).toJson()) > 0);
        manifest.close();
        QFile layer(dir.filePath("layers/settlements.geojson"));
        QVERIFY(layer.open(QIODevice::WriteOnly));
        QVERIFY(layer.write(R"({"type":"FeatureCollection","features":[
            {"type":"Feature","geometry":{"type":"Point","coordinates":[120,30]},
             "properties":{"dynasty":"isles","ancient":"East Bay","capital":true,"seatId":11,
                           "recordStart":1300,"recordEnd":1419,"appear":1300,"vanish":1419,"from":1300,"to":1418}},
            {"type":"Feature","geometry":{"type":"Point","coordinates":[120,30]},
             "properties":{"dynasty":"isles","ancient":"East Bay","capital":true,
                           "seatId":11,"affiliation":"青岛邦","province":"星州","adminPath":"青岛邦 · 星州 · 海郡",
                           "role":"郡治","adminEvidence":"沿革推定","adminNote":"据岛志。",
                           "recordStart":1300,"recordEnd":1419,"appear":1419,"vanish":1420,"from":1419,"to":1419}},
            {"type":"Feature","geometry":{"type":"Point","coordinates":[120,30]},
             "properties":{"dynasty":"isles","ancient":"Old Port","capital":false,
                           "appear":1420,"vanish":1600,"from":1420,"to":1599}}
        ]})") > 0);
        layer.close();
        QFile water(dir.filePath("layers/hydro_rivers.geojson"));
        QVERIFY(water.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(water.write(R"({"type":"FeatureCollection","features":[
            {"type":"Feature","geometry":{"type":"LineString","coordinates":[[119,31],[120,30],[121,29]]},
             "properties":{"name":"Tidewater South","layer":"river","displayRange":"1400–1419",
                           "remark":"Old channel","via":"Mill Farm","appear":1400,"vanish":1420}},
            {"type":"Feature","geometry":{"type":"LineString","coordinates":[[119,31],[120,32]]},
             "properties":{"name":"Tidewater North","layer":"river","appear":1420}}
        ]})") > 0);
        water.close();
        QFile lakes(dir.filePath("layers/hydro_lakes.geojson"));
        QVERIFY(lakes.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(lakes.write(R"({"type":"FeatureCollection","features":[
            {"type":"Feature","geometry":{"type":"Polygon","coordinates":[[[119,30],[120,31],[121,30],[119,30]]]},
             "properties":{"name":"Mirror Lake","layer":"lake","remark":"Modern reference"}}
        ]})") > 0);
        lakes.close();
        QFile passes(dir.filePath("layers/passes.geojson"));
        QVERIFY(passes.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(passes.write(R"({"type":"FeatureCollection","features":[
            {"type":"Feature","geometry":{"type":"Point","coordinates":[118,31]},
             "properties":{"title":"Cloud Gate","range_zh":"Hill","displayRange":"1401–1599","appear":1401}}
        ]})") > 0);
        passes.close();
        QFile routes(dir.filePath("layers/corridors.geojson"));
        QVERIFY(routes.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(routes.write(R"({"type":"FeatureCollection","features":[
            {"type":"Feature","geometry":{"type":"LineString","coordinates":[[115,31],[118,32],[121,29]]},
             "properties":{"kind":"road","key":"silk_a","layer":"corridor","title":"Amber Road West","label":"琥珀道",
                           "from":1400,"to":1419,"summary":"Long branch","via":"Lime Bay"}},
            {"type":"Feature","geometry":{"type":"LineString","coordinates":[[118,30],[119,32]]},
             "properties":{"kind":"road","key":"silk_b","layer":"corridor","title":"Amber Road East","label":"琥珀道",
                           "from":1420,"to":1425,"summary":"New branch"}},
            {"type":"Feature","geometry":{"type":"LineString","coordinates":[[118,31],[119,32]]},
             "properties":{"kind":"road","key":"post","layer":"corridor","title":"Pine Road","label":"松道",
                           "from":1400,"to":1420,"summary":"Crossing","aliases":"Fir Pass"}}
        ]})") > 0);
        routes.close();
        const auto writeFixture = [this](const QString& path, const QByteArray& bytes) {
            QFile file(dir.filePath(path));
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
        };
        QVERIFY(writeFixture("layers/evidence.geojson", R"({"type":"FeatureCollection","features":[
            {"type":"Feature","geometry":{"type":"Polygon","coordinates":[[[116,30],[118,30],[118,32],[116,32],[116,30]]]},
             "properties":{"layer":"evidence","title":"蓝湾守区","title_en":"Blue Bay","kind":"推定防区",
                 "kind_en":"Inferred area","detail":"岛志记守军。","limits":"外缘待考。","source":"Island notes",
                 "appear":1419,"vanish":1420,"tint":"#226699","aliases":"海堡"}},
            {"type":"Feature","geometry":{"type":"LineString","coordinates":[[117,30],[117,32]]},
             "properties":{"layer":"evidence","title":"红湾约界","title_en":"Red Bay","kindCode":"agreement",
                 "appear":1420,"vanish":1421,"tint":"#995511"}}
        ]})"));
        QVERIFY(writeFixture("layers/milestones.geojson", R"({"type":"FeatureCollection","features":[
            {"type":"Feature","geometry":{"type":"Point","coordinates":[117,31]},
             "properties":{"layer":"battle","year":1419,"dynasty":"isles","headline":"星港之战","label":"星港",
                 "headline_en":"Star Harbor","site_en":"West shore","detail_en":"A landing","source":"Log book",
                 "relatedSeatId":11,"relatedSeatYear":1418,"pinyinKeys":["xinggang"],"journeys":["ada","ben"]}},
            {"type":"Feature","geometry":{"type":"Point","coordinates":[118,31]},
             "properties":{"layer":"battle","year":1419,"dynasty":"isles","headline":"月湾之战","label":"月湾",
                 "relatedSeatId":11,"relatedSeatYear":1418,"headline_en":"Moon Bay","journeys":["ben"]}}
        ]})"));
        QVERIFY(writeFixture("content/person_profiles.json", R"([
            {"key":"ada","journeyKey":"ada","zh":"甲","en":"Ada"},
            {"key":"ben","journeyKey":"ben","zh":"乙","en":"Ben"}
        ])"));
        QVERIFY(writeFixture("content/historical_journeys.json", R"([
            {"key":"ada","titleZh":"甲行记","color":"#155e74","stops":[
                {"coord":[117,31],"year":1419,"ancientZh":"星港","titleZh":"星港"},
                {"coord":[118,31],"year":1419,"ancientZh":"月湾","titleZh":"月湾"}]},
            {"key":"ben","titleZh":"乙行记","color":"#8d3125","stops":[
                {"coord":[117,31.1],"year":1419,"ancientZh":"北岸","titleZh":"北岸"},
                {"coord":[118,31],"year":1419,"ancientZh":"月湾","titleZh":"月湾"},
                {"coord":[119,30],"year":1419,"ancientZh":"南岸","titleZh":"南岸"}]}
        ])"));
    }

    void datedNamesAndCapitalStatus() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dir.path(), 1419, QSize(1000, 680), &error), qPrintable(error));
        const auto style = QJsonDocument::fromJson(atlas.styleJson().toUtf8()).object();
        const auto points = style["sources"]["atlas-settlements"]["data"]["features"].toArray();
        QCOMPARE(points.size(), 1);
        auto hit = points.first().toObject().toVariantMap();
        auto hitProps = hit.value("properties").toMap();
        for (const auto& field : {"appear", "vanish", "from", "to"}) hitProps[field] = QVariant();
        hit["properties"] = hitProps;
        atlas.selectFeatures({hit});
        QVERIFY(atlas.selection().value("body").toString().contains("1419"));
        atlas.setYear(1420);
        atlas.selectFeatures({hit});
        QVERIFY(atlas.selection().isEmpty());
        for (const int year : {1419, 1420, 1419}) {
            atlas.setYear(year);
            atlas.openNearestPlace(30, 120);
            const QString name = year < 1420 ? "East Bay" : "Old Port";
            const auto card = atlas.selection();
            QCOMPARE(card.value("title").toString(), name);
            QVERIFY(!card.value("body").toString().contains(QString::number(year < 1420 ? 1420 : 1600)));
            auto props = card.value("properties").toMap();
            for (const auto& field : {"appear", "vanish", "from", "to"}) props[field] = props[field].toString();
            atlas.selectFeatures({QVariantMap{{"properties", props}, {"geometry", card.value("geometry")}}});
            QCOMPARE(atlas.selection().value("body").toString(), card.value("body").toString());
            QVERIFY(card.value("body").toString().contains(QString::number(year < 1420 ? 1419 : 1599)));
            const auto history = card.value("genealogy").toList();
            QCOMPARE(history.size(), 1);
            QCOMPARE(history.first().toMap().value("ancient").toString(), name);
            QCOMPARE(history.first().toMap().value("year").toInt(), year);
            atlas.openPlaceTraceAt(30, 120);
            const auto rows = atlas.placeTrace().value("rows").toList();
            QCOMPARE(rows.size(), 1);
            QVERIFY(rows.first().toMap().value("subText").toString().contains(name));
            QCOMPARE(rows.first().toMap().value("capitalLabel").toString().isEmpty(), year >= 1420);
        }
    }

    void datedAffiliation() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dir.path(), 1418, QSize(1000, 680), &error), qPrintable(error));
        const auto group = QStringLiteral("seats/青岛邦");
        QVERIFY(atlas.legendBounds(group).isEmpty());
        QCOMPARE(atlas.search("East Bay").size(), 1);
        const auto results = atlas.search("青岛邦星州");
        QCOMPARE(results.size(), 1);
        const auto item = results.first().toMap();
        QCOMPARE(item["year"].toInt(), 1419);
        QVERIFY(item["subtitle"].toString().contains("海郡"));
        atlas.setLayerGroupVisible("settlements", false);
        QSignalSpy changes(&atlas, &AtlasController::layerVisibilityChanged);
        QVERIFY(atlas.openMapResult(item));
        QCOMPARE(atlas.year(), 1419);
        QCOMPARE(atlas.affiliationLayers().size(), 2);
        for (const auto& id : atlas.affiliationLayers()) QVERIFY(changes.contains({id, true}));
        QCOMPARE(atlas.legendBounds(group)["west"].toDouble(), 120.0);
        QCOMPARE(atlas.legendItems().last().toMap()["seatGroup"].toString(), group);
        QCOMPARE(atlas.search("East Bay").size(), 1);
        QCOMPARE(atlas.search("East Bay").first().toMap()["year"].toInt(), 1419);
        const auto body = atlas.selection()["body"].toString();
        QVERIFY(body.contains("海郡") && body.contains("沿革推定") && body.contains("据岛志"));
        atlas.setYear(1420);
        QVERIFY(atlas.selection().isEmpty());
        QVERIFY(atlas.legendBounds(group).isEmpty());
        for (const auto& entry : atlas.legendItems()) QVERIFY(!entry.toMap().contains("seatGroup"));
    }

    void searchAndPicking() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dir.path(), 1419, QSize(1000, 680), &error), qPrintable(error));
        const auto style = QJsonDocument::fromJson(atlas.styleJson().toUtf8()).object();
        const auto hit = style["sources"]["atlas-settlements"]["data"]["features"].toArray().first().toVariant();
        const auto river = style["sources"]["atlas-hydro-rivers"]["data"]["features"].toArray();
        QCOMPARE(river.size(), 1);
        const auto riverHit = river.first().toObject().toVariantMap();
        const auto polygon = QVariantMap{{"properties", QVariantMap{{"layer", "polity"}, {"title", "Coast"}}}};
        atlas.selectFeatures({polygon, riverHit});
        QCOMPARE(atlas.selection().value("title").toString(), "Tidewater South");
        QVERIFY(atlas.selection().value("body").toString().contains("Old channel"));
        QCOMPARE(atlas.selectionBounds().value("east").toDouble(), 121.0);
        atlas.selectFeatures({polygon, riverHit, hit});
        QCOMPARE(atlas.selection().value("title").toString(), "East Bay");
        atlas.setYear(1420);
        atlas.selectFeatures({riverHit});
        QVERIFY(atlas.selection().isEmpty());
        QCOMPARE(atlas.search("Tidewater").size(), 2);
        for (const auto& query : {"Mill Farm", "Cloud Gate", "Old Port"}) {
            const auto found = atlas.search(query);
            QCOMPARE(found.size(), 1);
            const auto result = found.first().toMap();
            QVERIFY(atlas.openMapResult(result));
            QCOMPARE(atlas.year(), result.value("year").toInt());
            QCOMPARE(atlas.selection().value("title"), result.value("label"));
            QVERIFY(!atlas.selectionBounds().isEmpty());
        }
        auto stale = atlas.search("Mill Farm").first().toMap();
        stale["year"] = 1451;
        QVERIFY(!atlas.openMapResult(stale));
        QCOMPARE(atlas.year(), 1420);
        atlas.setLayerGroupVisible("hydro", false);
        atlas.setLayerGroupVisible("settlements", false);
        QSignalSpy visibility(&atlas, &AtlasController::layerVisibilityChanged);
        atlas.setYear(1419);
        QCOMPARE(visibility.size(), 0);
    }

    void datedSketches() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dir.path(), 1418, QSize(1000, 680), &error), qPrintable(error));
        QVERIFY(atlas.legendMeta()["sketches"].toList().isEmpty());
        QJsonArray features, cities, battles, rivers;
        connect(&atlas, &AtlasController::sourceUpdated, this, [&](const QString& id, const QVariantMap& params) {
            const auto records = QJsonDocument::fromJson(params.value("data").toByteArray()).object()["features"].toArray();
            if (id == "atlas-evidence") features = records;
            if (id == "atlas-settlements") cities = records;
            if (id == "atlas-milestones") battles = records;
            if (id == "atlas-hydro-rivers") rivers = records;
        });
        QCOMPARE(atlas.search("inferred area").size(), 1);
        const auto found = atlas.search("海堡");
        QCOMPARE(found.size(), 1);
        QVERIFY(atlas.openMapResult(found.first().toMap()));
        QCOMPARE(atlas.year(), 1419);
        QCOMPARE(features.size(), 1);
        auto hit = features.first().toObject().toVariantMap();
        hit.remove("geometry");
        atlas.selectFeatures({hit});
        QCOMPARE(atlas.selectionBounds()["east"].toDouble(), 118.0);
        QVERIFY(atlas.selection()["body"].toString().contains("外缘待考"));
        QVERIFY(atlas.selection()["body"].toString().contains("Island notes"));
        QCOMPARE(cities.size(), 1);
        QCOMPARE(battles.size(), 2);
        atlas.selectFeatures({hit, battles.first().toObject().toVariantMap()});
        QCOMPARE(atlas.activeMilestoneIndex(), 0);
        atlas.selectFeatures({hit, cities.first().toObject().toVariantMap()});
        QCOMPARE(atlas.selection()["title"].toString(), "East Bay");
        atlas.selectFeatures({hit});
        atlas.hoverFeatures({hit});
        atlas.setLayerGroupVisible("evidence", false);
        QVERIFY(atlas.selection().isEmpty() && atlas.hoverInfo().isEmpty());
        atlas.selectFeatures({hit});
        QVERIFY(atlas.selection().isEmpty());
        QSignalSpy visibility(&atlas, &AtlasController::layerVisibilityChanged);
        QVERIFY(atlas.openMapResult(atlas.legendMeta()["sketches"].toList().first().toMap()));
        QVERIFY(visibility.contains({QString("history-evidence-fill"), true}));
        QVERIFY(visibility.contains({QString("history-evidence-line"), true}));
        atlas.setLocale("en");
        QVERIFY(atlas.openMapResult(atlas.search("Red Bay").first().toMap()));
        QCOMPARE(atlas.year(), 1420);
        QCOMPARE(features.size(), 1);
        QCOMPARE(rivers.size(), 1);
        atlas.selectFeatures({rivers.first().toObject().toVariantMap(), features.first().toObject().toVariantMap()});
        QCOMPARE(atlas.selection()["title"].toString(), "Red Bay");
        QCOMPARE(atlas.selection()["geometry"].toMap()["type"].toString(), "LineString");
        atlas.selectFeatures({hit});
        QVERIFY(atlas.selection().isEmpty());
        atlas.setYear(1421);
        QVERIFY(features.isEmpty());
        QVERIFY(atlas.legendMeta()["sketches"].toList().isEmpty());
    }

    void referenceWater() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dir.path(), 1451, QSize(1000, 680), &error), qPrintable(error));
        const auto found = atlas.search("Mirror Lake");
        QCOMPARE(found.size(), 1);
        const auto result = found.first().toMap();
        QCOMPARE(result.value("year").toInt(), 1451);
        QCOMPARE(result.value("mapGroup").toString(), "lake");
        atlas.setLayerGroupVisible("hydro", false);
        QSignalSpy visibility(&atlas, &AtlasController::layerVisibilityChanged);
        QVERIFY(atlas.openMapResult(result));
        QCOMPARE(atlas.year(), 1451);
        QVERIFY(visibility.contains({QString("history-hydro-lakes"), true}));
        QCOMPARE(atlas.selectionBounds().value("west").toDouble(), 119.0);
        QVERIFY(atlas.selection().value("body").toString().contains("Modern reference"));
        QCOMPARE(atlas.search("Mill Farm").first().toMap().value("year").toInt(), 1400);
    }

    void datedRoutes() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dir.path(), 1419, QSize(1000, 680), &error), qPrintable(error));
        const auto sources = QJsonDocument::fromJson(atlas.styleJson().toUtf8()).object()["sources"].toObject();
        const auto labels = sources["atlas-corridor-labels"]["data"]["features"].toArray();
        QCOMPARE(labels.size(), 2);
        QCOMPARE(atlas.legendMeta()["corridors"].toList().size(), 2);
        auto label = labels.first().toObject().toVariantMap();
        auto props = label["properties"].toMap();
        props.remove("from");
        props.remove("to");
        label["properties"] = props;
        atlas.selectFeatures({label});
        QCOMPARE(atlas.selectionBounds()["west"].toDouble(), 115.0);
        QVERIFY(atlas.selection()["body"].toString().contains("1400"));
        QVERIFY(atlas.selection()["body"].toString().contains("Lime Bay"));
        atlas.toggleCorridorFocus("road");
        atlas.selectFeatures({label});
        QVERIFY(atlas.selection().isEmpty());
        QVERIFY(atlas.openMapResult(atlas.search("Lime Bay").first().toMap()));
        QVERIFY(atlas.corridorFocus().isEmpty());
        QCOMPARE(atlas.year(), 1419);
        atlas.toggleCorridorFocus("silk_land");
        QCOMPARE(atlas.corridorFocusBounds()["west"].toDouble(), 115.0);
        atlas.setLocale("en");
        QCOMPARE(atlas.legendMeta()["focusLabel"].toString(), "Silk Road");
        atlas.setLocale("zh");
        atlas.setYear(1420);
        QCOMPARE(atlas.corridorFocusBounds()["west"].toDouble(), 118.0);
        atlas.selectFeatures({label});
        QVERIFY(atlas.selection().isEmpty());
        QCOMPARE(atlas.search("Amber").first().toMap()["label"].toString(), "Amber Road East");
        atlas.setYear(1426);
        QVERIFY(atlas.corridorFocus().isEmpty());
        QVERIFY(atlas.legendMeta()["corridors"].toList().isEmpty());
        QVERIFY(atlas.openMapResult(atlas.search("Fir Pass").first().toMap()));
        QCOMPARE(atlas.year(), 1400);
        QCOMPARE(atlas.selection()["title"].toString(), "Pine Road");
    }

    void datedSiteLinks() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dir.path(), 1419, QSize(1280, 800), &error), qPrintable(error));
        const auto roles = atlas.search("郡治");
        QCOMPARE(roles.size(), 1);
        QVERIFY(atlas.openMapResult(roles.first().toMap()));
        QVERIFY(!atlas.selection().contains("relatedRecords"));
        atlas.setLocale("en");
        QVERIFY(atlas.openMapResult(atlas.search("Moon Bay").first().toMap()));
        const auto sites = atlas.selection()["relatedRecords"].toList();
        QCOMPARE(sites.size(), 1);
        QVERIFY(sites.first().toMap()["title"].toString().contains("East Bay"));
        QVERIFY(atlas.openMapResult(sites.first().toMap()));
        QCOMPARE(atlas.year(), 1418);
        QVERIFY(!atlas.selection()["body"].toString().contains("青岛邦"));
        const auto links = atlas.selection()["relatedRecords"].toList();
        QCOMPARE(links.size(), 2);
        QVERIFY(links.last().toMap()["titleEn"].toString().contains("Moon Bay"));
        QVERIFY(atlas.openMapResult(links.last().toMap()));
        QCOMPARE(atlas.year(), 1419);
        QCOMPARE(atlas.activeMilestoneIndex(), 1);
        QCOMPARE(atlas.selection()["title"].toString(), "Moon Bay");
    }

    void sameYearBattlesAndJourneys() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dir.path(), 1418, QSize(1280, 800), &error), qPrintable(error));
        QCOMPARE(atlas.activeMilestoneIndex(), -1);
        QJsonArray events, overlay;
        connect(&atlas, &AtlasController::sourceUpdated, this, [&](const QString& id, const QVariantMap& params) {
            if (id != "atlas-milestones" && id != "atlas-person-overlay") return;
            const auto data = QJsonDocument::fromJson(params.value("data").toByteArray()).object();
            (id == "atlas-milestones" ? events : overlay) = data["features"].toArray();
        });
        atlas.setLayerGroupVisible("milestones", false);
        const auto matches = atlas.search("xinggang");
        QCOMPARE(matches.size(), 1);
        QVERIFY(atlas.openMapResult(matches.first().toMap()));
        QCOMPARE(atlas.year(), 1419);
        QVERIFY(!atlas.territoryOnly());
        QCOMPARE(events.size(), 2);
        QCOMPARE(atlas.selection()["title"].toString(), "星港之战");
        QCOMPARE(atlas.activeMilestoneIndex(), 0);
        QCOMPARE(atlas.selection()["journeys"].toList().size(), 2);
        const auto hit = events.first().toObject().toVariantMap();
        atlas.setLocale("en");
        const auto other = atlas.search("Moon Bay");
        QCOMPARE(other.size(), 1);
        QVERIFY(atlas.openMapResult(other.first().toMap()));
        QCOMPARE(atlas.activeMilestoneIndex(), 1);
        QCOMPARE(atlas.selection()["title"].toString(), "Moon Bay");
        atlas.selectFeatures({hit});
        QCOMPARE(atlas.activeMilestoneIndex(), 0);
        QCOMPARE(atlas.selection()["title"].toString(), "Star Harbor");
        QVERIFY(atlas.selection()["subtitle"].toString().contains("West shore"));
        QVERIFY(atlas.selection()["body"].toString().contains("A landing"));
        QVERIFY(atlas.selection()["body"].toString().contains("Log book"));
        atlas.setLayerGroupVisible("milestones", false);
        atlas.selectFeatures({hit});
        QVERIFY(atlas.selection().isEmpty());
        atlas.setLayerGroupVisible("milestones", true);
        atlas.openPerson("ada");
        QCOMPARE(atlas.personStopIndex(), 0);
        const auto activeStop = [&]() {
            QStringList current;
            for (const auto& feature : overlay) {
                const auto props = feature.toObject()["properties"].toObject();
                if (props["current"].toBool()) current << props["title"].toString();
            }
            return current;
        };
        QCOMPARE(activeStop(), QStringList{"星港"});
        atlas.togglePersonPlayback();
        QTRY_COMPARE(atlas.personStopIndex(), 1);
        QCOMPARE(activeStop(), QStringList{"月湾"});
        atlas.stepPerson(-1);
        QCOMPARE(atlas.personStopIndex(), 0);
        QVERIFY(!atlas.personPlaying());
        atlas.addComparePerson("ben");
        QCOMPARE(atlas.personCompare().size(), 1);
        QCOMPARE(activeStop(), QStringList{"星港"});
        QCOMPARE(atlas.personCompare().first().toMap()["shared"].toStringList(), QStringList{"月湾"});
        QCOMPARE(atlas.personBounds()["east"].toDouble(), 119.0);
        QStringList shared;
        QStringList captions;
        for (const auto& feature : overlay) {
            const auto props = feature.toObject()["properties"].toObject();
            if (props.contains("label")) captions << props["label"].toString();
            if (props["kind"] == "shared") shared << props["title"].toString();
        }
        QCOMPARE(shared, QStringList{"月湾"});
        QCOMPARE(captions.count("月湾"), 1);
        atlas.setYear(1420);
        QVERIFY(events.isEmpty() && overlay.isEmpty());
        QVERIFY(!atlas.personActive());
        QCOMPARE(atlas.activeMilestoneIndex(), -1);
        atlas.selectFeatures({hit});
        QVERIFY(atlas.selection().isEmpty());
    }

    void searchInMapWindow() {
        AtlasController atlas;
        QString error;
        atlas.enableBundledFonts();
        QVERIFY2(atlas.load(dir.path(), 1419, QSize(1280, 800), &error), qPrintable(error));
        QMapNativeSettings settings;
        settings.setCacheDatabasePath(QStringLiteral(":memory:"));
        settings.setLocalFontFamily(atlas.uiFont());
        MapItem::setDefaultSettings(settings);
        qmlRegisterType<MapItem>("MapNative", 1, 0, "MapItem");
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("atlas", &atlas);
        QQmlComponent component(&engine, QUrl::fromLocalFile(MAPNATIVE_HISTORY_QML_DIR "/HistoryWindow.qml"));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        QScopedPointer<QQuickWindow> window(qobject_cast<QQuickWindow*>(component.create()));
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window.data()));
        auto* input = window->findChild<QQuickItem*>("searchInput");
        auto* map = window->findChild<MapItem*>("mapSlot");
        QVERIFY(input && map);
        connect(&atlas, &AtlasController::sourceUpdated, map, &MapItem::updateSourceData);
        connect(&atlas, &AtlasController::layerVisibilityChanged, map, &MapItem::setLayerVisibility);
        QTRY_VERIFY(map->property("loaded").toBool());
        input->forceActiveFocus();
        input->setProperty("text", "Cloud Gate");
        QTRY_COMPARE(window->property("searchResults").toList().size(), 1);
        QTest::keyClick(window.data(), Qt::Key_Return);
        QTRY_COMPARE(atlas.selection().value("title").toString(), "Cloud Gate");
        QTRY_VERIFY(std::abs(map->longitude() - 118.0) < 0.05);
        QTRY_VERIFY(input->property("text").toString().isEmpty());
        input->setProperty("text", "Tidewater");
        QTRY_COMPARE(window->property("searchResults").toList().size(), 2);
        auto* panel = window->findChild<QQuickItem*>("searchPanel");
        QVERIFY(panel);
        QTRY_VERIFY(panel->height() > 40);
        QTest::qWait(100);
        auto pos = panel->mapToScene(QPointF(panel->width()/2, panel->height()*0.72)).toPoint();
        QTest::mouseClick(window.data(), Qt::LeftButton, Qt::NoModifier, pos);
        QTRY_COMPARE(atlas.year(), 1420);
        QCOMPARE(atlas.selection().value("title").toString(), "Tidewater North");
        QTRY_VERIFY(input->property("text").toString().isEmpty());
        const auto visible = [map](double lat, double lon) {
            const auto xy = map->visiblePixelForCoordinate(lat, lon);
            return xy.size() == 2 && xy[0].toDouble() > 0 && xy[0].toDouble() < map->width() &&
                   xy[1].toDouble() > 0 && xy[1].toDouble() < map->height();
        };
        // The reading dock shifts the camera. Check both endpoints in the usable viewport.
        QTRY_VERIFY(map->zoom() > 7.0 && visible(31, 119) && visible(32, 120));
        input->forceActiveFocus();
        input->setProperty("text", "Mirror Lake");
        QTRY_COMPARE(window->property("searchResults").toList().size(), 1);
        QTest::keyClick(window.data(), Qt::Key_Return);
        QTRY_COMPARE(atlas.selection()["title"].toString(), "Mirror Lake");
        QCOMPARE(atlas.year(), 1420);
        QTRY_VERIFY(visible(30, 119) && visible(30, 121) && visible(31, 120));
        input->forceActiveFocus();
        input->setProperty("text", "Lime Bay");
        QTRY_COMPARE(window->property("searchResults").toList().size(), 1);
        QTest::keyClick(window.data(), Qt::Key_Return);
        QTRY_COMPARE(atlas.year(), 1400);
        QCOMPARE(atlas.selection()["title"].toString(), "Amber Road West");
        QTRY_VERIFY(visible(31, 115) && visible(32, 118) && visible(29, 121));
        input->forceActiveFocus();
        input->setProperty("text", "xinggang");
        QTRY_COMPARE(window->property("searchResults").toList().size(), 1);
        QTest::keyClick(window.data(), Qt::Key_Return);
        QTRY_COMPARE(atlas.selection()["title"].toString(), "星港之战");
        QString target;
        std::function<QQuickItem*(QQuickItem*)> findButton = [&](QQuickItem* item) -> QQuickItem* {
            if (!item->isVisible()) return nullptr;
            if (item->objectName() == target) return item;
            for (auto* child : item->childItems())
                if (auto* button = findButton(child)) return button;
            return nullptr;
        };
        const auto clickLink = [&](const QString& name) {
            target = name;
            QTRY_VERIFY(findButton(window->contentItem()));
            // Wait for the new delegates to be positioned before mapping their centers.
            QSignalSpy frame(window.data(), &QQuickWindow::frameSwapped);
            window->update();
            QTRY_VERIFY(!frame.isEmpty());
            auto* button = findButton(window->contentItem());
            QVERIFY(button);
            const auto center = button->mapToScene(button->boundingRect().center()).toPoint();
            QTest::mouseClick(window.data(), Qt::LeftButton, Qt::NoModifier, center);
        };
        clickLink("related-settlement-1418");
        QTRY_COMPARE(atlas.year(), 1418);
        QTRY_COMPARE(atlas.selection()["title"].toString(), "East Bay");
        clickLink("related-milestone-1419");
        QTRY_COMPARE(atlas.year(), 1419);
        QTRY_COMPARE(atlas.selection()["title"].toString(), "星港之战");
        auto* layers = window->findChild<QQuickItem*>("layerPanel");
        QVERIFY(layers);
        window->setProperty("layerPanelOpen", true);
        QTRY_COMPARE(layers->opacity(), 1.0);
        clickLink("layer-toggle-evidence");
        QTRY_VERIFY(!atlas.legendMeta()["sketchesVisible"].toBool());
        window->setProperty("layerPanelOpen", false);
        if (window->property("adaptive").toBool()) window->setProperty("sheet", "legend");
        clickLink("sketch-0");
        QTRY_VERIFY(window->property("canRead").toBool());
        QTRY_COMPARE(atlas.selection()["title"].toString(), "蓝湾守区");
        QVERIFY(atlas.legendMeta()["sketchesVisible"].toBool());
        QTRY_VERIFY(visible(30, 116) && visible(32, 118));
        QVERIFY(atlas.openMapResult(atlas.search("xinggang").first().toMap()));
        clickLink("journey-ada");
        QTRY_VERIFY(atlas.personActive());
        QCOMPARE(atlas.personInfo()["key"].toString(), "ada");
        QTRY_VERIFY(visible(31, 117) && visible(31, 118));
    }
};

QTEST_MAIN(SettlementTest)
#include "settlement_test.moc"
