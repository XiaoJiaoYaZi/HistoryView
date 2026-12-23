#include <mapnative/util/environment.hpp>
#include "atlas_controller.hpp"

#include <QTemporaryDir>
#include <QtTest>

class SettlementTest final : public QObject {
    Q_OBJECT

private slots:
    void datedNamesAndCapitalStatus() {
        QTemporaryDir dir;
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
};

QTEST_MAIN(SettlementTest)
#include "settlement_test.moc"
