#include <mapnative/util/environment.hpp>
#include "atlas_controller.hpp"
#include <mapitem.hpp>

#include <QCommandLineParser>
#include <QCursor>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHoverEvent>
#include <QImageWriter>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSGRendererInterface>
#include <QSettings>
#include <QScreen>
#include <QTimer>
#include <QUrl>
#include <QtQml/qqml.h>

#include <algorithm>
#include <memory>
#include <optional>

namespace {

QSize parseSize(const QString& spec, const QSize& fallback) {
    const QStringList parts = spec.toLower().split(QLatin1Char('x'));
    if (parts.size() == 2 && parts[0].toInt() > 0 && parts[1].toInt() > 0)
        return QSize(parts[0].toInt(), parts[1].toInt());
    return fallback;
}

bool writeCapture(const QImage& image, const QString& path) {
    if (image.isNull()) {
        qWarning() << "grabWindow returned a null image";
        return false;
    }
    const QFileInfo info(path);
    if (!info.absolutePath().isEmpty()) QDir().mkpath(info.absolutePath());
    QImageWriter writer(path);
    if (!writer.write(image)) {
        qWarning() << "Could not save capture to" << path << writer.errorString();
        return false;
    }
    qInfo().noquote() << "capture:" << path << image.size();
    return true;
}

QString defaultDataDir() {
    const QString fromEnv = qEnvironmentVariable(MAPNATIVE_ENV_KEY(HISTORY_DATA));
    if (!fromEnv.isEmpty()) return fromEnv;
    const QDir app(QCoreApplication::applicationDirPath());
    const QStringList candidates = {
        app.filePath(QStringLiteral("atlas")),
        app.filePath(QStringLiteral("../data/atlas")),
        QDir::current().filePath(QStringLiteral("data/atlas")),
        app.filePath(QStringLiteral("../history-data/historical")),
        app.filePath(QStringLiteral("../../HistoryView-DataBuilder/jiangshan/preview")),
        QDir::current().filePath(QStringLiteral("history-data/historical")),
    };
    for (const QString& dir : candidates) {
        if (QFileInfo::exists(dir + QStringLiteral("/manifest.json"))) return QDir::cleanPath(dir);
    }
    return app.filePath(QStringLiteral("demo"));
}

} // namespace

int main(int argc, char* argv[]) {
    const bool vulkan = qgetenv(MAPNATIVE_ENV_KEY(RENDER_BACKEND)).toLower() == "vulkan";
    if (vulkan && !QMapNative::enableVulkanRendering()) {
        qCritical("This Qt binding was built without Vulkan");
        return 1;
    }

    // The Windows QML compositor is D3D11 in the normal Vulkan-map setup.
    // QSG_RHI_BACKEND=vulkan can still be selected explicitly for experiments.
    auto graphicsApi = QSGRendererInterface::OpenGL;
    if (vulkan) {
        graphicsApi = QSGRendererInterface::Vulkan;
#ifdef Q_OS_WIN
        if (qgetenv("QSG_RHI_BACKEND").toLower() != "vulkan")
            graphicsApi = QSGRendererInterface::Direct3D11;
#endif
    }
    qputenv("QSG_RHI_BACKEND", graphicsApi == QSGRendererInterface::Direct3D11 ? "d3d11" :
                                     graphicsApi == QSGRendererInterface::Vulkan ? "vulkan" : "opengl");
    if (qEnvironmentVariableIsSet(MAPNATIVE_ENV_KEY(GL_INFO))) qputenv("QSG_INFO", "1");

    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("mapnative-history"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1"));
    QQuickWindow::setGraphicsApi(graphicsApi);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("HistoryView historical map (Qt Quick)"));
    parser.addHelpOption();
    QCommandLineOption dataOption(QStringLiteral("history-data"),
                                  QStringLiteral("Atlas data directory (default: repository data/atlas or built-in demo)."),
                                  QStringLiteral("dir"));
    QCommandLineOption yearOption(QStringLiteral("year"),
                                  QStringLiteral("Atlas year (negative = BCE; default: 1415)."),
                                  QStringLiteral("year"));
    QCommandLineOption switchYearOption(QStringLiteral("switch-year"),
                                        QStringLiteral("After the first render, switch to this year (test helper)."),
                                        QStringLiteral("year"));
    QCommandLineOption layersOffOption(QStringLiteral("layers-off"),
                                       QStringLiteral("Comma-separated layer groups to hide (test helper)."),
                                       QStringLiteral("groups"));
    QCommandLineOption autoplayOption(QStringLiteral("autoplay"),
                                      QStringLiteral("Start timeline playback after the first render (test helper)."));
    QCommandLineOption stepNodeOption(QStringLiteral("step-node"),
                                      QStringLiteral("Step to the next/previous historical node (test helper)."),
                                      QStringLiteral("direction"));
    QCommandLineOption queryOption(QStringLiteral("query"),
                                   QStringLiteral("Query features at logical x,y after the first render (test helper)."),
                                   QStringLiteral("x,y"));
    QCommandLineOption clickOption(QStringLiteral("click"),
                                   QStringLiteral("Synthesize a map click at logical x,y (test helper)."),
                                   QStringLiteral("x,y"));
    QCommandLineOption hoverOption(QStringLiteral("hover"),
                                   QStringLiteral("Synthesize a map hover at logical x,y (test helper)."),
                                   QStringLiteral("x,y"));
    QCommandLineOption searchOption(QStringLiteral("search"),
                                    QStringLiteral("Print search results for a query (test helper)."),
                                    QStringLiteral("query"));
    QCommandLineOption doubleClickOption(QStringLiteral("double-click"),
                                         QStringLiteral("Synthesize a map double-click at logical x,y (test helper)."),
                                         QStringLiteral("x,y"));
    QCommandLineOption personOption(QStringLiteral("person"),
                                    QStringLiteral("Open a person journey/story/relic by key (test helper)."),
                                    QStringLiteral("key"));
    QCommandLineOption personStepOption(QStringLiteral("person-step"),
                                        QStringLiteral("Step the active person journey after opening (test helper)."),
                                        QStringLiteral("direction"));
    QCommandLineOption personPlayOption(QStringLiteral("person-play"),
                                        QStringLiteral("Start person journey auto-tour after opening (test helper)."));
    QCommandLineOption quizOption(QStringLiteral("quiz"),
                                  QStringLiteral("Start an atlas quiz (locate/date) (test helper)."),
                                  QStringLiteral("mode"));
    QCommandLineOption quizAutoOption(QStringLiteral("quiz-auto"),
                                      QStringLiteral("Auto-answer the active quiz (test helper)."));
    QCommandLineOption topicOption(QStringLiteral("topic"),
                                   QStringLiteral("Open a featured topic by slug (test helper)."),
                                   QStringLiteral("slug"));
    QCommandLineOption shareOption(QStringLiteral("share"),
                                   QStringLiteral("Copy and print the current share text (test helper)."));
    QCommandLineOption comparePersonOption(QStringLiteral("compare-person"),
                                           QStringLiteral("Add a compare person after --person opens (test helper)."),
                                           QStringLiteral("key"));
    QCommandLineOption selectFeatureOption(QStringLiteral("select-feature"),
                                           QStringLiteral("Select a snapshot feature as layer:title (test helper)."),
                                           QStringLiteral("layer:title"));
    QCommandLineOption exportPosterOption(QStringLiteral("export-poster"),
                                          QStringLiteral("Invoke the QML poster export and quit (test helper)."));
    QCommandLineOption localeOption(QStringLiteral("locale"),
                                    QStringLiteral("UI/content language: zh or en (test helper)."),
                                    QStringLiteral("lang"));
    QCommandLineOption sizeOption(QStringLiteral("size"), QStringLiteral("Window size, e.g. 1280x800."),
                                  QStringLiteral("WxH"));
    QCommandLineOption captureOption({QStringLiteral("c"), QStringLiteral("capture")},
                                     QStringLiteral("Save the composed window and quit."), QStringLiteral("file"));
    QCommandLineOption delayOption(QStringLiteral("delay"),
                                   QStringLiteral("Extra wait before capture in ms (default: 1200)."),
                                   QStringLiteral("ms"));
    QCommandLineOption centerOption(QStringLiteral("center"),
                                    QStringLiteral("Camera centre \"lat,lon\" (overrides the snapshot bbox)."),
                                    QStringLiteral("lat,lon"));
    QCommandLineOption zoomOption({QStringLiteral("z"), QStringLiteral("zoom")},
                                  QStringLiteral("Camera zoom (overrides the snapshot bbox)."),
                                  QStringLiteral("zoom"));
    QCommandLineOption bearingOption(QStringLiteral("bearing"), QStringLiteral("Camera bearing."),
                                     QStringLiteral("degrees"));
    QCommandLineOption pitchOption(QStringLiteral("pitch"), QStringLiteral("Camera pitch."),
                                   QStringLiteral("degrees"));
    QCommandLineOption fontModeOption(QStringLiteral("font-mode"),
                                      QStringLiteral("Map lettering: historical, classic or modern."),
                                      QStringLiteral("mode"));
    parser.addOption(fontModeOption);
    parser.addOption(dataOption);
    parser.addOption(yearOption);
    parser.addOption(switchYearOption);
    parser.addOption(layersOffOption);
    parser.addOption(autoplayOption);
    parser.addOption(stepNodeOption);
    parser.addOption(queryOption);
    parser.addOption(clickOption);
    parser.addOption(hoverOption);
    parser.addOption(searchOption);
    parser.addOption(doubleClickOption);
    parser.addOption(personOption);
    parser.addOption(personStepOption);
    parser.addOption(personPlayOption);
    parser.addOption(quizOption);
    parser.addOption(quizAutoOption);
    parser.addOption(topicOption);
    parser.addOption(shareOption);
    parser.addOption(comparePersonOption);
    parser.addOption(selectFeatureOption);
    parser.addOption(exportPosterOption);
    parser.addOption(localeOption);
    parser.addOption(sizeOption);
    parser.addOption(captureOption);
    parser.addOption(delayOption);
    parser.addOption(centerOption);
    parser.addOption(zoomOption);
    parser.addOption(bearingOption);
    parser.addOption(pitchOption);
    parser.process(app);

    const QString dataDir = parser.isSet(dataOption) ? parser.value(dataOption) : defaultDataDir();
    bool yearOk = false;
    int year = parser.isSet(yearOption) ? parser.value(yearOption).toInt(&yearOk) : 1415;
    if (parser.isSet(yearOption) && !yearOk) {
        qCritical() << "Invalid --year value";
        return 1;
    }

    QSize windowSize(1280, 800);
    if (parser.isSet(sizeOption))
        windowSize = parseSize(parser.value(sizeOption), windowSize);
    else if (qEnvironmentVariableIsSet(MAPNATIVE_ENV_KEY(WINDOW_SIZE)))
        windowSize = parseSize(qEnvironmentVariable(MAPNATIVE_ENV_KEY(WINDOW_SIZE)), windowSize);

    QSettings preferences(QStringLiteral("MapboxGL"), QStringLiteral("HistoryAtlas"));
    AtlasController atlas;
    atlas.enableBundledFonts();
    const auto mode = parser.isSet(fontModeOption) ? parser.value(fontModeOption)
        : preferences.value(QStringLiteral("fontMode"), QStringLiteral("historical")).toString();
    atlas.setFontMode(mode);
    if (parser.isSet(fontModeOption) && atlas.fontMode() != mode) {
        qCritical() << "Invalid --font-mode, expected historical, classic or modern";
        return 1;
    }
    QObject::connect(&atlas, &AtlasController::fontModeChanged, &preferences, [&] {
        preferences.setValue(QStringLiteral("fontMode"), atlas.fontMode());
    });
    QString loadError;
    if (!atlas.load(dataDir, year, windowSize, &loadError)) {
        qCritical().noquote() << "Cannot load historical atlas data from" << dataDir << ":" << loadError;
        qCritical().noquote() << "Use --history-data <directory containing manifest.json> or unset data overrides to run the demo.";
        return 1;
    }
    qInfo().noquote() << "Atlas directory:" << QDir(dataDir).absolutePath();
    qInfo().noquote() << "History atlas:" << atlas.yearLabel() << atlas.dynastyTitle() << atlas.snapshotKey()
                      << "style bytes:" << atlas.styleJson().size();

    auto settings = MapItem::desktopSettings();
    if (qEnvironmentVariableIsSet("MAPBOX_ACCESS_TOKEN"))
        settings.setAccessToken(qEnvironmentVariable("MAPBOX_ACCESS_TOKEN"));
    // CJK labels are generated locally; no remote glyph PBF is required.
    settings.setLocalFontFamily(atlas.uiFont().isEmpty() ? QStringLiteral("Microsoft YaHei") : atlas.uiFont());
    MapItem::setDefaultSettings(settings);

    qmlRegisterType<MapItem>("MapNative", 1, 0, "MapItem");

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("atlas"), &atlas);
    engine.setInitialProperties({{QStringLiteral("width"), windowSize.width()},
                                 {QStringLiteral("height"), windowSize.height()}});
    engine.load(QUrl(QStringLiteral("qrc:/history/qml/HistoryWindow.qml")));
    if (engine.rootObjects().isEmpty()) {
        qCritical("Could not load qrc:/history/qml/HistoryWindow.qml");
        return 1;
    }
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    auto* map = window ? window->findChild<MapItem*>() : nullptr;
    if (!window || !map) {
        qCritical("The history QML scene does not contain a MapItem");
        return 1;
    }

    double latitude = atlas.centerLatitude();
    double longitude = atlas.centerLongitude();
    double zoom = atlas.zoom();
    if (parser.isSet(centerOption)) {
        const QStringList parts = parser.value(centerOption).split(QLatin1Char(','));
        if (parts.size() == 2) {
            latitude = parts[0].toDouble();
            longitude = parts[1].toDouble();
        }
    } else {
        if (qEnvironmentVariableIsSet(MAPNATIVE_ENV_KEY(LAT))) latitude = qEnvironmentVariable(MAPNATIVE_ENV_KEY(LAT)).toDouble();
        if (qEnvironmentVariableIsSet(MAPNATIVE_ENV_KEY(LON))) longitude = qEnvironmentVariable(MAPNATIVE_ENV_KEY(LON)).toDouble();
    }
    if (parser.isSet(zoomOption)) zoom = parser.value(zoomOption).toDouble();
    else if (qEnvironmentVariableIsSet(MAPNATIVE_ENV_KEY(ZOOM))) zoom = qEnvironmentVariable(MAPNATIVE_ENV_KEY(ZOOM)).toDouble();
    double bearing = parser.isSet(bearingOption) ? parser.value(bearingOption).toDouble() : 0.0;
    if (qEnvironmentVariableIsSet(MAPNATIVE_ENV_KEY(BEARING)) && !parser.isSet(bearingOption))
        bearing = qEnvironmentVariable(MAPNATIVE_ENV_KEY(BEARING)).toDouble();
    double pitch = parser.isSet(pitchOption) ? parser.value(pitchOption).toDouble() : 0.0;
    if (qEnvironmentVariableIsSet(MAPNATIVE_ENV_KEY(PITCH)) && !parser.isSet(pitchOption))
        pitch = qEnvironmentVariable(MAPNATIVE_ENV_KEY(PITCH)).toDouble();

    map->setZoom(zoom);
    map->centerOn(latitude, longitude);
    map->setBearing(bearing);
    map->setPitch(pitch);
    qInfo().noquote() << "camera:" << map->latitude() << map->longitude() << "zoom" << map->zoom()
                      << "size" << windowSize;

    QObject::connect(&atlas, &AtlasController::sourceUpdated, window,
                     [map](const QString& id, const QVariantMap& params) {
                         map->updateSourceData(id, params);
                     });
    QObject::connect(&atlas, &AtlasController::layerVisibilityChanged, window,
                     [map](const QString& layer, bool visible) {
                         map->setLayerVisibility(layer, visible);
                     });

    window->show();
    // Apply logical dimensions on the actual monitor after Windows chooses its DPI.
    const bool explicitSize = parser.isSet(sizeOption) || qEnvironmentVariableIsSet(MAPNATIVE_ENV_KEY(WINDOW_SIZE));
    QTimer::singleShot(0, window, [window, windowSize, explicitSize] {
        QSize target = windowSize;
        if (!explicitSize && window->screen()) {
            const auto frame = window->frameMargins();
            const QSize available = window->screen()->availableGeometry().marginsRemoved(frame).size();
            target = target.boundedTo(available);
        }
        window->resize(target);
    });
    const bool switchRequested = parser.isSet(switchYearOption);
    bool switchYearOk = false;
    const int switchYear = switchRequested ? parser.value(switchYearOption).toInt(&switchYearOk) : 0;
    if (switchRequested && !switchYearOk) {
        qCritical() << "Invalid --switch-year value";
        return 1;
    }
    auto switched = std::make_shared<bool>(!switchRequested);
    if (switchRequested) {
        QTimer::singleShot(800, &atlas, [&atlas, switchYear, switched] {
            atlas.setYear(switchYear);
            *switched = true;
            qInfo().noquote() << "switched year to" << atlas.yearLabel() << atlas.dynastyTitle()
                              << atlas.snapshotKey();
        });
    }
    if (parser.isSet(layersOffOption)) {
        const QStringList groups = parser.value(layersOffOption).split(QLatin1Char(','), Qt::SkipEmptyParts);
        QTimer::singleShot(800, &atlas, [&atlas, groups] {
            for (const QString& group : groups) atlas.setLayerGroupVisible(group, false);
            qInfo().noquote() << "hid layer groups:" << groups.join(QLatin1Char(','));
        });
    }
    if (parser.isSet(autoplayOption)) {
        QTimer::singleShot(800, &atlas, [&atlas] {
            atlas.startPlayback();
            qInfo().noquote() << "autoplay started at" << atlas.yearLabel()
                              << "speed" << atlas.playSpeed();
        });
    }
    if (parser.isSet(stepNodeOption)) {
        bool ok = false;
        const int direction = parser.value(stepNodeOption).toInt(&ok);
        if (!ok) {
            qCritical() << "Invalid --step-node value";
            return 1;
        }
        QTimer::singleShot(800, &atlas, [&atlas, direction] {
            atlas.stepNode(direction);
            qInfo().noquote() << "stepped node to" << atlas.yearLabel() << atlas.snapshotKey();
        });
    }
    const auto parsePoint = [](const QStringList& parts, QPointF* point) {
        if (parts.size() != 2) return false;
        bool okX = false, okY = false;
        const double x = parts.at(0).toDouble(&okX);
        const double y = parts.at(1).toDouble(&okY);
        if (!okX || !okY) return false;
        *point = QPointF(x, y);
        return true;
    };
    QStringList queryLayers = {
        QStringLiteral("history-evidence-fill"), QStringLiteral("history-evidence-line"),
        QStringLiteral("history-polity-fill"), QStringLiteral("history-polity-border"),
        QStringLiteral("history-region-border"), QStringLiteral("history-settlements"),
        QStringLiteral("history-capitals"), QStringLiteral("history-passes"), QStringLiteral("history-milestones"),
        QStringLiteral("history-milestone-labels"), QStringLiteral("history-corridors"), QStringLiteral("history-corridor-labels"), QStringLiteral("history-hydro-lakes"),
        QStringLiteral("history-hydro-rivers"), QStringLiteral("history-modern-provinces"),
    };
    queryLayers.append(atlas.affiliationLayers());
    if (parser.isSet(queryOption)) {
        QPointF point;
        if (!parsePoint(parser.value(queryOption).split(QLatin1Char(',')), &point)) {
            qCritical() << "Invalid --query value";
            return 1;
        }
        QTimer::singleShot(1500, &atlas, [map, point, queryLayers] {
            const QVariantList hits = map->queryRenderedFeatures(point.x(), point.y(), queryLayers);
            qInfo().noquote() << "query hits:" << hits.size();
            const int shown = std::min<int>(5, static_cast<int>(hits.size()));
            for (int i = 0; i < shown; ++i) {
                const QVariantMap properties = hits.at(i).toMap().value(QStringLiteral("properties")).toMap();
                qInfo().noquote() << "  hit" << i << "title:"
                                  << properties.value(QStringLiteral("title")).toString()
                                  << "layer:" << properties.value(QStringLiteral("layer")).toString()
                                  << "ancient:" << properties.value(QStringLiteral("ancient")).toString();
            }
        });
    }
    if (parser.isSet(clickOption)) {
        QPointF point;
        if (!parsePoint(parser.value(clickOption).split(QLatin1Char(',')), &point)) {
            qCritical() << "Invalid --click value";
            return 1;
        }
        QTimer::singleShot(1500, map, [map, window, point] {
            const QPointF global(window->mapToGlobal(point.toPoint()));
            QMouseEvent press(QEvent::MouseButtonPress, point, global, Qt::LeftButton, Qt::LeftButton,
                              Qt::NoModifier);
            QCoreApplication::sendEvent(map, &press);
            QMouseEvent release(QEvent::MouseButtonRelease, point, global, Qt::LeftButton, Qt::NoButton,
                                Qt::NoModifier);
            QCoreApplication::sendEvent(map, &release);
            qInfo().noquote() << "clicked map at" << point;
        });
    }
    if (parser.isSet(hoverOption)) {
        QPointF point;
        if (!parsePoint(parser.value(hoverOption).split(QLatin1Char(',')), &point)) {
            qCritical() << "Invalid --hover value";
            return 1;
        }
        QTimer::singleShot(1500, map, [map, window, point] {
            QCursor::setPos(window->mapToGlobal(point.toPoint()));
            QHoverEvent move(QEvent::HoverMove, point,
                             QPointF(window->mapToGlobal(point.toPoint())), point, Qt::NoModifier);
            QCoreApplication::sendEvent(map, &move);
            qInfo().noquote() << "hovered map at" << point;
        });
    }
    if (parser.isSet(searchOption)) {
        const QString query = parser.value(searchOption);
        const QVariantList results = atlas.search(query);
        qInfo().noquote() << "search" << query << "results:" << results.size();
        for (int i = 0; i < std::min<int>(5, static_cast<int>(results.size())); ++i) {
            const QVariantMap result = results.at(i).toMap();
            qInfo().noquote() << "  result" << i << result.value(QStringLiteral("kind")).toString()
                              << result.value(QStringLiteral("label")).toString()
                              << "year:" << result.value(QStringLiteral("year")).toInt()
                              << "personKey:" << result.value(QStringLiteral("personKey")).toString()
                              << "topicSlug:" << result.value(QStringLiteral("topicSlug")).toString();
        }
    }
    if (parser.isSet(doubleClickOption)) {
        QPointF point;
        if (!parsePoint(parser.value(doubleClickOption).split(QLatin1Char(',')), &point)) {
            qCritical() << "Invalid --double-click value";
            return 1;
        }
        QTimer::singleShot(1500, map, [map, window, point] {
            const QPointF global(window->mapToGlobal(point.toPoint()));
            QMouseEvent press(QEvent::MouseButtonDblClick, point, global, Qt::LeftButton, Qt::LeftButton,
                              Qt::NoModifier);
            QCoreApplication::sendEvent(map, &press);
            qInfo().noquote() << "double-clicked map at" << point;
        });
    }
    if (parser.isSet(personOption)) {
        const QString key = parser.value(personOption);
        QTimer::singleShot(800, &atlas, [&atlas, key] {
            atlas.openPerson(key);
            qInfo().noquote() << "opened person" << key << atlas.yearLabel();
        });
        if (parser.isSet(personStepOption)) {
            bool ok = false;
            const int direction = parser.value(personStepOption).toInt(&ok);
            if (!ok) {
                qCritical() << "Invalid --person-step value";
                return 1;
            }
            QTimer::singleShot(1600, &atlas, [&atlas, direction] {
                atlas.stepPerson(direction);
                qInfo().noquote() << "person step" << direction << "->" << atlas.yearLabel();
            });
        }
        if (parser.isSet(personPlayOption)) {
            QTimer::singleShot(1600, &atlas, [&atlas] {
                atlas.togglePersonPlayback();
                qInfo().noquote() << "person auto-tour started";
            });
        }
    }
    if (parser.isSet(quizOption)) {
        const QString mode = parser.value(quizOption);
        QTimer::singleShot(800, &atlas, [&atlas, mode] {
            if (mode == QStringLiteral("daily"))
                atlas.startDailyQuiz();
            else
                atlas.startQuiz(mode);
            qInfo().noquote() << "quiz started" << mode;
        });
        if (parser.isSet(quizAutoOption)) {
            QTimer::singleShot(1300, &atlas, [&atlas] {
                for (int i = 0; i < 5 && atlas.quizActive() && !atlas.quizFinished(); ++i) {
                    const QVariantMap question = atlas.quizQuestion();
                    if (question.value(QStringLiteral("kind")).toString() == QStringLiteral("locate")) {
                        const QVariantList coord = question.value(QStringLiteral("coord")).toList();
                        if (coord.size() == 2)
                            atlas.submitQuizGuess(coord.at(1).toDouble(), coord.at(0).toDouble());
                    } else {
                        const QVariantList options = question.value(QStringLiteral("options")).toList();
                        const QString correct = question.value(QStringLiteral("correct")).toString();
                        for (int option = 0; option < options.size(); ++option) {
                            if (options.at(option).toString() == correct) {
                                atlas.answerQuizOption(option);
                                break;
                            }
                        }
                    }
                    atlas.nextQuizQuestion();
                }
                qInfo().noquote() << "quiz auto finished score" << atlas.quizScore()
                                  << atlas.quizTitle();
            });
        }
    }
    if (parser.isSet(topicOption)) {
        const QString slug = parser.value(topicOption);
        QTimer::singleShot(800, &atlas, [&atlas, slug] {
            atlas.openTopic(slug);
            qInfo().noquote() << "opened topic" << slug;
        });
    }
    if (parser.isSet(shareOption)) {
        QTimer::singleShot(1700, &atlas, [&atlas] {
            qInfo().noquote() << "share text:" << atlas.shareText();
            atlas.copyShareText();
        });
    }
    if (parser.isSet(personOption) && parser.isSet(comparePersonOption)) {
        const QString key = parser.value(comparePersonOption);
        QTimer::singleShot(1200, &atlas, [&atlas, key] {
            atlas.addComparePerson(key);
            qInfo().noquote() << "compare person added" << key;
        });
    }
    if (parser.isSet(selectFeatureOption)) {
        const QString value = parser.value(selectFeatureOption);
        const int separator = value.indexOf(QLatin1Char(':'));
        if (separator <= 0) {
            qCritical() << "Invalid --select-feature value";
            return 1;
        }
        const QString layer = value.left(separator);
        const QString title = value.mid(separator + 1);
        QTimer::singleShot(800, &atlas, [&atlas, layer, title] {
            atlas.selectFeature(layer, title);
            qInfo().noquote() << "selected feature" << layer << title
                              << atlas.selection().value(QStringLiteral("modernProvinces")).toStringList();
        });
    }
    if (parser.isSet(exportPosterOption)) {
        QTimer::singleShot(2500, window, [window] {
            QMetaObject::invokeMethod(window, "exportPoster");
            qInfo().noquote() << "poster export requested";
        });
        QTimer::singleShot(4200, &app, [&atlas] {
            const bool ok = !atlas.lastPosterPath().isEmpty() &&
                            QFileInfo::exists(atlas.lastPosterPath());
            qInfo().noquote() << "poster:" << atlas.lastPosterPath() << "exists:" << ok;
            QCoreApplication::exit(ok ? 0 : 2);
        });
    }
    if (parser.isSet(localeOption)) {
        const QString locale = parser.value(localeOption);
        QTimer::singleShot(500, &atlas, [&atlas, locale] { atlas.setLocale(locale); });
    }

    QString capturePath = parser.isSet(captureOption) ? parser.value(captureOption)
                                                      : qEnvironmentVariable(MAPNATIVE_ENV_KEY(CAPTURE));
    if (!capturePath.isEmpty()) {
        const int delay = parser.isSet(delayOption)
                              ? parser.value(delayOption).toInt()
                              : (qEnvironmentVariableIsSet(MAPNATIVE_ENV_KEY(CAPTURE_DELAY_MS))
                                     ? qEnvironmentVariableIntValue(MAPNATIVE_ENV_KEY(CAPTURE_DELAY_MS))
                                     : 1200);
        auto* timer = new QTimer(window);
        QElapsedTimer clock;
        clock.start();
        QObject::connect(timer, &QTimer::timeout, window, [=]() {
            const qint64 elapsed = clock.elapsed();
            const bool ready = elapsed >= delay && *switched && map->isLoaded() && map->renderedFrames() > 2;
            const bool timedOut = elapsed > 30000;
            if (!ready && !timedOut) return;
            timer->stop();
            if (timedOut && !map->isLoaded())
                qWarning() << "Timed out waiting for the historical map style; capturing anyway";
            qInfo() << "viewport" << window->size() << "scale" << window->devicePixelRatio()
                    << "body" << window->property("bodySize").toInt();
            if (window->rendererInterface()->graphicsApi() == QSGRendererInterface::Vulkan) {
                const auto grab = window->contentItem()->grabToImage();
                if (!grab) {
                    QCoreApplication::exit(2);
                    return;
                }
                QObject::connect(grab.data(), &QQuickItemGrabResult::ready, window,
                                 [grab, capturePath] {
                                     QCoreApplication::exit(writeCapture(grab->image(), capturePath) ? 0 : 2);
                                 },
                                 Qt::SingleShotConnection);
            } else {
                QCoreApplication::exit(writeCapture(window->grabWindow(), capturePath) ? 0 : 2);
            }
        });
        qInfo().noquote() << "Will capture to" << capturePath << "once the historical map has rendered";
        timer->start(100);
    }

    const int result = app.exec();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    return result;
}
