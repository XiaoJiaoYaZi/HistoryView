#include <mapnative/util/environment.hpp>
#include "atlas_controller.hpp"

#include "mapitem.hpp"
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest>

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
        QFile layer(dir.filePath("layers/settlements.geojson"));
        QVERIFY(layer.open(QIODevice::WriteOnly));
        QVERIFY(layer.write(R"({"type":"FeatureCollection","features":[
            {"type":"Feature","geometry":{"type":"Point","coordinates":[120,30]},
             "properties":{"dynasty":"isles","ancient":"East Bay","capital":true,
                           "appear":1300,"vanish":1420,"from":1300,"to":1419}},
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
        input->setProperty("text", "Lime Bay");
        QTRY_COMPARE(window->property("searchResults").toList().size(), 1);
        QTest::keyClick(window.data(), Qt::Key_Return);
        QTRY_COMPARE(atlas.year(), 1400);
        QCOMPARE(atlas.selection()["title"].toString(), "Amber Road West");
        QTRY_VERIFY(visible(31, 115) && visible(32, 118) && visible(29, 121));
    }
};

QTEST_MAIN(SettlementTest)
#include "settlement_test.moc"
