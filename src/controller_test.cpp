#include <mapnative/util/environment.hpp>
#include "atlas_controller.hpp"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSignalSpy>
#include <QVariantList>
#include <QVariantMap>
#include <QtTest>

class HistoryControllerTest final : public QObject {
    Q_OBJECT

private:
    QString dataDir_;

private slots:
    void initTestCase() {
        dataDir_ = qEnvironmentVariable(MAPNATIVE_ENV_KEY(HISTORY_DATA));
        if (dataDir_.isEmpty())
            dataDir_ = QDir(QDir::currentPath()).filePath(QStringLiteral("history-data/converted"));
        if (!QDir(dataDir_).exists(QStringLiteral("manifest.json")))
            QSKIP("history data missing; run: node scripts/convert-jiangshan.cjs");
    }

    void loadAndYear() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        QCOMPARE(atlas.year(), 1415);
        QCOMPARE(atlas.dynastyTitle(), QStringLiteral("明"));
        QCOMPARE(atlas.eraLabel(), QStringLiteral("明永乐十三年"));
        QCOMPARE(atlas.snapshotKey(), QStringLiteral("s_ming_1409"));
        QVERIFY(!atlas.styleJson().isEmpty());
        QVERIFY(!atlas.timelineBands().isEmpty());
        QVERIFY(!atlas.chronicleEvents().isEmpty());
        QVERIFY(!atlas.activeMilestone().isEmpty());
        QVERIFY(atlas.activeMilestone().value(QStringLiteral("coord")).toList().size() == 2);
        QVERIFY(!atlas.activeMilestone().value(QStringLiteral("eraLabel")).toString().isEmpty());
        const QVariantMap firstEvent = atlas.chronicleEvents().first().toMap();
        atlas.openMilestone(0);
        QCOMPARE(atlas.year(), firstEvent.value(QStringLiteral("year")).toInt());
        QCOMPARE(atlas.activeMilestoneIndex(), 0);
        atlas.closeMilestone();
        QVERIFY(atlas.activeMilestone().isEmpty());
        QVERIFY(!atlas.legendItems().isEmpty());
        QCOMPARE(atlas.topicList().size(), 9);
    }

    void yearSwitching() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        QSignalSpy yearSpy(&atlas, &AtlasController::yearChanged);
        atlas.setYear(-403);
        QCOMPARE(atlas.year(), -403);
        QCOMPARE(atlas.dynastyTitle(), QStringLiteral("战国"));
        QVERIFY(yearSpy.count() >= 1);
        atlas.setYear(0);
        QVERIFY(atlas.year() != 0);
    }

    void searchIndex() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));

        const QVariantList pinyin = atlas.search(QStringLiteral("sanjiafenjin"));
        QCOMPARE(pinyin.size(), 1);
        QCOMPARE(pinyin.first().toMap().value(QStringLiteral("kind")).toString(),
                 QStringLiteral("事件"));

        bool foundEra = false;
        for (const QVariant& result : atlas.search(QStringLiteral("永乐"))) {
            const QVariantMap map = result.toMap();
            if (map.value(QStringLiteral("kind")).toString() == QStringLiteral("年号") &&
                map.value(QStringLiteral("label")).toString() == QStringLiteral("明永乐")) {
                foundEra = true;
            }
        }
        QVERIFY(foundEra);

        bool foundEraPinyin = false;
        for (const QVariant& result : atlas.search(QStringLiteral("yongle"))) {
            const QVariantMap map = result.toMap();
            if (map.value(QStringLiteral("kind")).toString() == QStringLiteral("年号") &&
                map.value(QStringLiteral("label")).toString() == QStringLiteral("明永乐")) {
                foundEraPinyin = true;
            }
        }
        QVERIFY(foundEraPinyin);

        bool foundPersonKey = false;
        for (const QVariant& result : atlas.search(QStringLiteral("苏轼"))) {
            const QVariantMap map = result.toMap();
            if (map.value(QStringLiteral("personKey")).toString() == QStringLiteral("sushi"))
                foundPersonKey = true;
        }
        QVERIFY(foundPersonKey);

        bool foundTopic = false;
        for (const QVariant& result : atlas.search(QStringLiteral("杜甫"))) {
            const QVariantMap map = result.toMap();
            if (map.value(QStringLiteral("topicSlug")).toString() == QStringLiteral("dufu-763"))
                foundTopic = true;
        }
        QVERIFY(foundTopic);
        bool foundPersonPinyin = false;
        for (const QVariant& result : atlas.search(QStringLiteral("sushi"))) {
            const QVariantMap map = result.toMap();
            if (map.value(QStringLiteral("kind")).toString() == QStringLiteral("人物") &&
                map.value(QStringLiteral("label")).toString() == QStringLiteral("苏轼"))
                foundPersonPinyin = true;
        }
        QVERIFY(foundPersonPinyin);
        bool foundAncientPinyin = false;
        for (const QVariant& result : atlas.search(QStringLiteral("changan"))) {
            const QVariantMap map = result.toMap();
            if (map.value(QStringLiteral("kind")).toString() == QStringLiteral("古城") &&
                map.value(QStringLiteral("label")).toString().contains(QStringLiteral("长安")))
                foundAncientPinyin = true;
        }
        QVERIFY(foundAncientPinyin);
        bool foundPeriodPinyin = false;
        for (const QVariant& result : atlas.search(QStringLiteral("ming"))) {
            const QVariantMap map = result.toMap();
            if (map.value(QStringLiteral("kind")).toString() == QStringLiteral("时期") &&
                map.value(QStringLiteral("label")).toString() == QStringLiteral("明"))
                foundPeriodPinyin = true;
        }
        QVERIFY(foundPeriodPinyin);
        QCOMPARE(atlas.search(QStringLiteral("明")).first().toMap().value(QStringLiteral("kind")).toString(),
                 QStringLiteral("时期"));
        QCOMPARE(atlas.search(QStringLiteral("yongle")).first().toMap().value(QStringLiteral("kind")).toString(),
                 QStringLiteral("年号"));
        QCOMPARE(atlas.search(QStringLiteral("sanjiafenjin")).first().toMap().value(QStringLiteral("kind")).toString(),
                 QStringLiteral("事件"));
        QCOMPARE(atlas.search(QStringLiteral("杜甫")).first().toMap().value(QStringLiteral("kind")).toString(),
                 QStringLiteral("人物"));
        QVERIFY(atlas.search(QStringLiteral("明")).size() <= 30);
    }

    void nearestPlace() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        atlas.openNearestPlace(34.26, 108.94);
        QVERIFY(!atlas.selection().isEmpty());
        QCOMPARE(atlas.selection().value(QStringLiteral("kind")).toString(), QStringLiteral("古城"));
        QVERIFY(!atlas.selectionBounds().isEmpty());
        QVERIFY(!atlas.selection().value(QStringLiteral("genealogy")).toList().isEmpty());
    }

    void polygonHitSelectsWholeMultiPolygon() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 264, QSize(1280, 800), &error), qPrintable(error));
        atlas.selectLegend(QStringLiteral("吴"));
        const QVariantMap fullBounds = atlas.selectionBounds();
        QVERIFY(fullBounds.value(QStringLiteral("east")).toDouble() > 121.0);
        atlas.clearSelection();

        // A map click returns only the polygon part under the cursor. The
        // selection must still restore all parts of the snapshot MultiPolygon.
        const QVariantMap properties{
            {QStringLiteral("layer"), QStringLiteral("polity")},
            {QStringLiteral("title"), QStringLiteral("吴")},
            {QStringLiteral("title_en"), QStringLiteral("Wu")},
            {QStringLiteral("role"), QStringLiteral("rival")},
        };
        const QVariantMap partialGeometry{
            {QStringLiteral("type"), QStringLiteral("Polygon")},
            {QStringLiteral("coordinates"), QVariantList{QVariantList{
                 QVariantList{105.0, 22.0}, QVariantList{110.0, 22.0},
                 QVariantList{110.0, 26.0}, QVariantList{105.0, 26.0},
                 QVariantList{105.0, 22.0}}}},
        };
        const QVariantList hits{QVariantMap{
            {QStringLiteral("properties"), properties},
            {QStringLiteral("geometry"), partialGeometry},
        }};
        atlas.selectFeatures(hits);
        QCOMPARE(atlas.selection().value(QStringLiteral("title")).toString(), QStringLiteral("吴"));
        const QVariantMap selectedBounds = atlas.selectionBounds();
        QCOMPARE(selectedBounds.value(QStringLiteral("west")).toDouble(),
                 fullBounds.value(QStringLiteral("west")).toDouble());
        QCOMPARE(selectedBounds.value(QStringLiteral("east")).toDouble(),
                 fullBounds.value(QStringLiteral("east")).toDouble());
        QCOMPARE(selectedBounds.value(QStringLiteral("south")).toDouble(),
                 fullBounds.value(QStringLiteral("south")).toDouble());
        QCOMPARE(selectedBounds.value(QStringLiteral("north")).toDouble(),
                 fullBounds.value(QStringLiteral("north")).toDouble());
    }

    void personJourney() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        atlas.openPerson(QStringLiteral("sushi"));
        QVERIFY(atlas.personActive());
        QCOMPARE(atlas.personStopCount(), 13);
        QCOMPARE(atlas.year(), 1056);
        atlas.stepPerson(1);
        QCOMPARE(atlas.personStopIndex(), 1);
        QCOMPARE(atlas.year(), 1057);
        atlas.closePerson();
        QVERIFY(!atlas.personActive());
    }

    void personCompare() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        atlas.openPerson(QStringLiteral("sushi"));
        atlas.addComparePerson(QStringLiteral("libai"));
        QCOMPARE(atlas.personCompare().size(), 1);
        QCOMPARE(atlas.personCompare().first().toMap().value(QStringLiteral("key")).toString(),
                 QStringLiteral("libai"));
        QVERIFY(!atlas.personCompare().first().toMap().value(QStringLiteral("stopTitle")).toString().isEmpty());
        atlas.setYear(1100);
        QVERIFY(!atlas.personCompare().first().toMap().value(QStringLiteral("stopTitle")).toString().isEmpty());
        atlas.removeComparePerson(QStringLiteral("libai"));
        QCOMPARE(atlas.personCompare().size(), 0);
        atlas.closePerson();
        atlas.openPerson(QStringLiteral("dufu"));
        atlas.addComparePerson(QStringLiteral("libai"));
        const QStringList shared =
            atlas.personCompare().first().toMap().value(QStringLiteral("shared")).toStringList();
        QVERIFY(shared.contains(QStringLiteral("洛阳")) || shared.contains(QStringLiteral("长安")));
        QVERIFY(atlas.personRangeStart() <= 712);
        QVERIFY(atlas.personRangeEnd() >= 762);
        atlas.closePerson();
    }

    void legendInteraction() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        atlas.selectLegend(QStringLiteral("明"));
        QCOMPARE(atlas.selection().value(QStringLiteral("title")).toString(), QStringLiteral("明"));
        QVERIFY(!atlas.selectionBounds().isEmpty());
        atlas.hoverLegend(QStringLiteral("明"));
        QCOMPARE(atlas.hoverInfo().value(QStringLiteral("title")).toString(), QStringLiteral("明"));
        atlas.clearHover();
        QVERIFY(atlas.hoverInfo().isEmpty());
    }

    void modernProvinceMapping() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        atlas.selectFeature(QStringLiteral("region"), QStringLiteral("南直隶"));
        QCOMPARE(atlas.selection().value(QStringLiteral("title")).toString(),
                 QStringLiteral("南直隶"));
        const QStringList provinces =
            atlas.selection().value(QStringLiteral("modernProvinces")).toStringList();
        QVERIFY(provinces.contains(QStringLiteral("江苏省")) ||
                provinces.contains(QStringLiteral("安徽省")) ||
                provinces.contains(QStringLiteral("上海市")));
    }

    void timelineStepping() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        const int before = atlas.year();
        atlas.stepNode(1);
        QVERIFY(atlas.year() > before);
        atlas.startPlayback();
        QVERIFY(atlas.isPlaying());
        atlas.stopPlayback();
        QVERIFY(!atlas.isPlaying());
    }

    void modernCityReferences() {
        if (!QFile::exists(dataDir_ + "/layers/modern_settlements.geojson")) QSKIP("optional modern cities");
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1948, QSize(1280, 800), &error), qPrintable(error));
        QVERIFY(!atlas.layerVisible("history-modern-provinces"));
        QVERIFY(!atlas.layerVisible("history-modern-province-label"));
        QVERIFY(atlas.attribution().contains("OpenStreetMap"));
        const auto results = atlas.search(QStringLiteral("深圳市"));
        QVERIFY(!results.isEmpty());
        const auto result = results.first().toMap();
        QCOMPARE(result.value("kind").toString(), QStringLiteral("现代城市"));
        QVERIFY(atlas.openMapResult(result));
        QCOMPARE(atlas.year(), 2026);
        QCOMPARE(atlas.selection().value("kind").toString(), QStringLiteral("现代城市"));
        QVERIFY(atlas.layerVisible("history-modern-provinces"));
        QVERIFY(atlas.layerVisible("history-modern-province-label"));
        atlas.setLayerGroupVisible("modernProvinces", false);
        atlas.setLayerGroupVisible("modernProvinceNames", false);
        atlas.setYear(2008);
        QVERIFY(!atlas.layerVisible("history-modern-provinces"));
        QVERIFY(!atlas.layerVisible("history-modern-province-label"));
        const auto beijing = atlas.search(QStringLiteral("Beijing"));
        QVERIFY(!beijing.isEmpty());
        QVERIFY(atlas.openMapResult(beijing.first().toMap()));
        if (atlas.hasModernProvinces()) {
            const auto provinces = atlas.search(QStringLiteral("四川省"));
            QVERIFY(!provinces.isEmpty());
            QVERIFY(atlas.openMapResult(provinces.first().toMap()));
            QCOMPARE(atlas.selection().value("kind").toString(), QStringLiteral("现代省名"));
            QVERIFY(atlas.layerVisible("history-modern-province-label"));
        }
        QCOMPARE(atlas.year(), 2008);
        QVERIFY(!atlas.layerVisible("history-passes"));
        atlas.setYear(250);
        QSignalSpy changes(&atlas, &AtlasController::sourceUpdated);
        atlas.setYear(1949);
        QVERIFY(atlas.layerVisible("history-modern-provinces"));
        bool found = false;
        for (const auto& args : changes) {
            if (args.first().toString() != "atlas-settlements") continue;
            const auto fc = QJsonDocument::fromJson(args.at(1).toMap().value("data").toByteArray()).object();
            const auto cities = fc.value("features").toArray();
            QCOMPARE(cities.size(), 300);
            for (const auto& f : cities) QVERIFY(f.toObject().value("properties").toObject().value("modernReference").toBool());
            found = true;
        }
        QVERIFY(found);
        atlas.setYear(1948);
        QVERIFY(!atlas.layerVisible("history-modern-provinces"));
        QVERIFY(!atlas.layerVisible("history-modern-province-label"));
    }

    void modernPrcEventsThroughCurrentYear() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 2026, QSize(1280, 800), &error), qPrintable(error));
        QCOMPARE(atlas.year(), 2026);
        QCOMPARE(atlas.maxYear(), 2026);
        QCOMPARE(atlas.dynastyTitle(), QStringLiteral("中华人民共和国"));
        QVERIFY(atlas.eraLabel().isEmpty());

        const QVariantList events = atlas.chronicleEvents();
        QVERIFY(events.size() >= 23);
        bool hasFounding = false;
        bool hasReform = false;
        bool hasCurrentYear = false;
        for (const QVariant& value : events) {
            const int year = value.toMap().value(QStringLiteral("year")).toInt();
            hasFounding |= year == 1949;
            hasReform |= year == 1978;
            hasCurrentYear |= year == 2026;
        }
        QVERIFY(hasFounding);
        QVERIFY(hasReform);
        QVERIFY(hasCurrentYear);
        QCOMPARE(atlas.activeMilestone().value(QStringLiteral("year")).toInt(), 2026);
        QVERIFY(atlas.activeMilestone().value(QStringLiteral("source")).toString().contains(
            QStringLiteral("第十五个五年规划")));

        atlas.setYear(2025);
        QCOMPARE(atlas.activeMilestone().value(QStringLiteral("year")).toInt(), 2025);
        atlas.setYear(1948);
        QSignalSpy changes(&atlas, &AtlasController::sourceUpdated);
        atlas.setYear(1949);
        QCOMPARE(atlas.snapshotKey(), QStringLiteral("s_prc"));
        bool cleared = false;
        for (const auto& args : changes) {
            if (args.first().toString() != "atlas-ghost") continue;
            const auto data = QJsonDocument::fromJson(args.at(1).toMap().value("data").toByteArray()).object();
            cleared = data.value("features").isArray() && data.value("features").toArray().isEmpty();
        }
        QVERIFY(cleared);
        QVERIFY(!atlas.search(QStringLiteral("Winter Olympic")).isEmpty());
    }

    void placeTracePage() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        atlas.openPlaceTraceAt(34.26, 108.94);
        QVERIFY(atlas.placeTraceActive());
        const QVariantMap trace = atlas.placeTrace();
        QVERIFY(trace.value(QStringLiteral("heading")).toString().contains(QStringLiteral("西安")));
        QCOMPARE(trace.value(QStringLiteral("rows")).toList().size(), 18);
        QVERIFY(trace.value(QStringLiteral("totalEvents")).toInt() > 60);

        bool tangHasGuannei = false;
        bool hasTangEvent = false;
        bool xihanHasCategories = false;
        int zhanguoEventCount = -1;
        bool zhanguoHasYiqu = false;
        for (const QVariant& value : trace.value(QStringLiteral("rows")).toList()) {
            const QVariantMap row = value.toMap();
            if (row.value(QStringLiteral("key")).toString() == QStringLiteral("zhanguo")) {
                const QVariantList events = row.value(QStringLiteral("events")).toList();
                zhanguoEventCount = events.size();
                for (const QVariant& eventValue : events) {
                    if (eventValue.toMap().value(QStringLiteral("year")).toInt() == -272)
                        zhanguoHasYiqu = true;
                }
            }
            if (row.value(QStringLiteral("key")).toString() == QStringLiteral("tang")) {
                tangHasGuannei = row.value(QStringLiteral("mainText")).toString().contains(
                    QStringLiteral("关内道"));
                hasTangEvent = !row.value(QStringLiteral("events")).toList().isEmpty();
            }
            if (row.value(QStringLiteral("key")).toString() == QStringLiteral("xihan")) {
                xihanHasCategories = row.value(QStringLiteral("mainText")).toString()
                                         == QStringLiteral("司隶（刺史部） · 关中（内史）（郡）");
            }
        }
        QVERIFY(tangHasGuannei);
        QVERIFY(hasTangEvent);
        QVERIFY(xihanHasCategories);
        QCOMPARE(zhanguoEventCount, 4);
        QVERIFY(zhanguoHasYiqu);

        atlas.closePlaceTrace();
        QVERIFY(!atlas.placeTraceActive());
        QVERIFY(atlas.placeTrace().isEmpty());
    }

    void phaseLegendMetadata() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 352, QSize(1280, 800), &error), qPrintable(error));
        const QVariantMap meta = atlas.legendMeta();
        QCOMPARE(meta.value(QStringLiteral("badge")).toString(),
                 QStringLiteral("东晋 · 阶段 8/23 (352—369)"));
        QCOMPARE(meta.value(QStringLiteral("phaseIndex")).toInt(), 7);
        QCOMPARE(meta.value(QStringLiteral("phaseCount")).toInt(), 23);
        const QVariantList dots = meta.value(QStringLiteral("dots")).toList();
        QCOMPARE(dots.size(), 23);
        QCOMPARE(dots.at(7).toMap().value(QStringLiteral("startYear")).toInt(), 352);
        QVERIFY(dots.at(7).toMap().value(QStringLiteral("active")).toBool());
        QVERIFY(meta.value(QStringLiteral("caption")).toString().startsWith(
            QStringLiteral("前燕灭冉魏入据中原")));
        QVERIFY(meta.value(QStringLiteral("hasNeighbors")).toBool());
        QVERIFY(meta.value(QStringLiteral("hasPasses")).toBool());
        bool hasRoad = false;
        for (const QVariant& corridor : meta.value(QStringLiteral("corridors")).toList()) {
            if (corridor.toMap().value(QStringLiteral("kind")).toString() == QStringLiteral("road"))
                hasRoad = true;
        }
        QVERIFY(hasRoad);
    }

    void corridorFocusGroups() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 352, QSize(1280, 800), &error), qPrintable(error));
        QVERIFY(atlas.corridorFocus().isEmpty());
        QVERIFY(atlas.styleJson().contains(QStringLiteral("history-corridors-focus")));
        bool hasRoadDash = false;
        for (const QVariant& value : atlas.legendMeta().value(QStringLiteral("corridors")).toList()) {
            const QVariantMap corridor = value.toMap();
            if (corridor.value(QStringLiteral("group")).toString() == QStringLiteral("silk_land")
                && corridor.value(QStringLiteral("dash")).toList().size() == 2)
                hasRoadDash = true;
        }
        QVERIFY(hasRoadDash);
        atlas.toggleCorridorFocus(QStringLiteral("silk_land"));
        QCOMPARE(atlas.corridorFocus(), QStringLiteral("silk_land"));
        QCOMPARE(atlas.legendMeta().value(QStringLiteral("focusLabel")).toString(),
                 QStringLiteral("陆上丝路 / 古道"));
        const QVariantMap bounds = atlas.corridorFocusBounds();
        QVERIFY(bounds.value(QStringLiteral("west")).toDouble() <
                bounds.value(QStringLiteral("east")).toDouble());
        QVERIFY(bounds.value(QStringLiteral("south")).toDouble() <
                bounds.value(QStringLiteral("north")).toDouble());
        atlas.clearCorridorFocus();
        QVERIFY(atlas.corridorFocus().isEmpty());

        atlas.setYear(174);
        atlas.toggleCorridorFocus(QStringLiteral("zhidao"));
        QCOMPARE(atlas.corridorFocus(), QStringLiteral("zhidao"));
        QCOMPARE(atlas.legendMeta().value(QStringLiteral("focusLabel")).toString(),
                 QStringLiteral("秦直道"));
        atlas.clearCorridorFocus();
    }

    void posterPath() {
        const QString tempDir = QDir::currentPath() + QStringLiteral("/build-qt6/test-posters");
        QVERIFY(QDir().mkpath(tempDir));
        qputenv("MAPNATIVE_HISTORY_POSTER_DIR", tempDir.toUtf8());
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        const QUrl url = atlas.nextPosterFileUrl();
        QVERIFY(url.isLocalFile());
        QVERIFY(atlas.lastPosterPath().endsWith(QStringLiteral(".png")));
        QCOMPARE(url.toLocalFile(), atlas.lastPosterPath());
        QVERIFY(atlas.lastPosterPath().startsWith(tempDir));
    }

    void topicReader() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        atlas.openTopic(QStringLiteral("dufu-763"));
        QVERIFY(atlas.topicActive());
        QCOMPARE(atlas.topicInfo().value(QStringLiteral("year")).toInt(), 763);
        QVERIFY(atlas.topicInfo().value(QStringLiteral("title")).toString().contains(QStringLiteral("杜甫")));
        QVERIFY(atlas.topicInfo().value(QStringLiteral("places")).toList().size() >= 4);
        QVERIFY(!atlas.topicInfo().value(QStringLiteral("placeBounds")).toMap().isEmpty());
        QVERIFY(atlas.shareText().contains(QStringLiteral("专题")));
        atlas.closeTopic();
        QVERIFY(!atlas.topicActive());
    }

    void quizDate() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        atlas.startQuiz(QStringLiteral("date"));
        QVERIFY(atlas.quizActive());
        QCOMPARE(atlas.quizCount(), 5);
        for (int i = 0; i < 5; ++i) {
            const QVariantMap question = atlas.quizQuestion();
            const QVariantList options = question.value(QStringLiteral("options")).toList();
            const QString correct = question.value(QStringLiteral("correct")).toString();
            int correctIndex = -1;
            for (int option = 0; option < options.size(); ++option) {
                if (options.at(option).toString() == correct) {
                    correctIndex = option;
                    break;
                }
            }
            QVERIFY(correctIndex >= 0);
            atlas.answerQuizOption(correctIndex);
            QVERIFY(atlas.quizAnswered());
            atlas.nextQuizQuestion();
        }
        QVERIFY(atlas.quizFinished());
        QCOMPARE(atlas.quizScore(), 100);
        QCOMPARE(atlas.quizTitle(), QStringLiteral("舆图宗师"));
        QVERIFY(atlas.shareText().contains(QStringLiteral("100/100")));
        atlas.closeQuiz();
    }

    void quizLocate() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        atlas.startQuiz(QStringLiteral("locate"));
        QVERIFY(atlas.quizActive());
        QCOMPARE(atlas.quizCount(), 5);
        for (int i = 0; i < 5; ++i) {
            const QVariantMap question = atlas.quizQuestion();
            const QVariantList coord = question.value(QStringLiteral("coord")).toList();
            QCOMPARE(coord.size(), 2);
            atlas.submitQuizGuess(coord.at(1).toDouble(), coord.at(0).toDouble());
            QVERIFY(atlas.quizAnswered());
            atlas.nextQuizQuestion();
        }
        QVERIFY(atlas.quizFinished());
        QCOMPARE(atlas.quizScore(), 100);
        atlas.closeQuiz();
    }

    void dailyQuiz() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        atlas.startDailyQuiz();
        QVERIFY(atlas.quizActive());
        QVERIFY(atlas.quizDaily());
        const QString firstPrompt = atlas.quizQuestion().value(QStringLiteral("prompt")).toString();
        const QString firstMode = atlas.quizMode();
        atlas.closeQuiz();
        atlas.startDailyQuiz();
        QCOMPARE(atlas.quizMode(), firstMode);
        QCOMPARE(atlas.quizQuestion().value(QStringLiteral("prompt")).toString(), firstPrompt);
        atlas.closeQuiz();
    }

    void dailyBestPersistence() {
        const QString directory = QDir::currentPath() + QStringLiteral("/build-qt6/test-progress");
        QVERIFY(QDir().mkpath(directory));
        QFile::remove(directory + QStringLiteral("/daily-best.json"));
        qputenv("MAPNATIVE_HISTORY_PROGRESS_DIR", directory.toUtf8());
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        atlas.startDailyQuiz();
        QVERIFY(atlas.quizActive());
        for (int i = 0; i < 5 && !atlas.quizFinished(); ++i) {
            const QVariantMap question = atlas.quizQuestion();
            if (question.value(QStringLiteral("kind")).toString() == QStringLiteral("locate")) {
                const QVariantList coord = question.value(QStringLiteral("coord")).toList();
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
        QVERIFY(atlas.quizFinished());
        QCOMPARE(atlas.quizScore(), 100);
        QCOMPARE(atlas.dailyBestScore(), 100);

        AtlasController second;
        QVERIFY2(second.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        second.startDailyQuiz();
        QCOMPARE(second.dailyBestScore(), 100);
        second.closeQuiz();
    }

    void viewportTypography() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 741, QSize(390, 844), &error), qPrintable(error));
        QHash<QString, int> sizes;
        const auto style = QJsonDocument::fromJson(atlas.styleJson().toUtf8()).object();
        for (const auto& value : style.value("layers").toArray()) {
            const auto layer = value.toObject();
            if (layer.value("type") == "symbol")
                sizes.insert(layer.value("id").toString(), layer.value("layout").toObject().value("text-size").toInt());
        }
        QCOMPARE(sizes.size(), 7);
        QSignalSpy visibility(&atlas, &AtlasController::layerVisibilityChanged);
        atlas.setLayerGroupVisible("settlements", false);
        QVERIFY(visibility.contains({QStringLiteral("history-capitals"), false}));
        QVERIFY(visibility.contains({QStringLiteral("history-capital-labels"), false}));
        QCOMPARE(sizes.value("history-polity-label"), 22);
        QCOMPARE(sizes.value("history-capital-labels"), 17);
        QCOMPARE(sizes.value("history-settlement-labels"), 13);
        QCOMPARE(atlas.bodySize(), 15);
        QSignalSpy styles(&atlas, &AtlasController::styleJsonChanged);
        QSignalSpy updates(&atlas, &AtlasController::layerTextSizeChanged);
        connect(&atlas, &AtlasController::layerTextSizeChanged, this,
                [&](const QString& id, int size) { sizes[id] = size; });
        atlas.setViewportSize(393, 852);
        atlas.setViewportSize(0, 0);
        QCOMPARE(updates.size(), 0);
        atlas.setViewportSize(844, 390);
        QCOMPARE(updates.size(), 7);
        QCOMPARE(sizes.value("history-polity-label"), 24);
        QCOMPARE(sizes.value("history-region-label"), 15);
        QCOMPARE(sizes.value("history-modern-province-label"), 14);
        QCOMPARE(sizes.value("history-pass-labels"), 12);
        QCOMPARE(sizes.value("history-hydro-labels"), 12);
        atlas.setViewportSize(1024, 768);
        QCOMPARE(sizes.value("history-polity-label"), 28);
        QCOMPARE(atlas.bodySize(), 16);
        atlas.setViewportSize(1280, 800);
        QCOMPARE(sizes.value("history-polity-label"), 32);
        QCOMPARE(atlas.bodySize(), 14);
        atlas.setViewportSize(1920, 1080);
        QCOMPARE(sizes.value("history-polity-label"), 36);
        QCOMPARE(atlas.bodySize(), 16);
        atlas.setViewportSize(3840, 2160);
        QCOMPARE(sizes.value("history-polity-label"), 40);
        QCOMPARE(atlas.bodySize(), 18);
        QCOMPARE(styles.size(), 0);
        QCOMPARE(atlas.year(), 741);
    }

    void offlineStyleAndAttribution() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        const QJsonObject style = QJsonDocument::fromJson(atlas.styleJson().toUtf8()).object();
        QCOMPARE(style.value(QStringLiteral("projection")).toObject().value(QStringLiteral("name")).toString(),
                 QStringLiteral("globe"));
        bool reachedLabels = false;
        QString lastLayer;
        QSet<QString> worldLayers;
        for (const QJsonValue& value : style.value(QStringLiteral("layers")).toArray()) {
            const QJsonObject layer = value.toObject();
            lastLayer = layer.value(QStringLiteral("id")).toString();
            if (layer.value(QStringLiteral("type")) == QStringLiteral("symbol")) {
                reachedLabels = true;
                const int size = layer.value(QStringLiteral("layout")).toObject().value(QStringLiteral("text-size")).toInt();
                QVERIFY(size >= (lastLayer == QStringLiteral("history-polity-label") ? 26 : 14));
            } else {
                QVERIFY2(!reachedLabels, qPrintable(lastLayer));
            }
            if (layer.value(QStringLiteral("source")) == QStringLiteral("atlas-world"))
                worldLayers.insert(layer.value(QStringLiteral("id")).toString());
        }
        QCOMPARE(lastLayer, QStringLiteral("history-polity-label"));
        QVERIFY(worldLayers.contains(QStringLiteral("history-world-fill")));
        QVERIFY(worldLayers.contains(QStringLiteral("history-world-border")));
        const QJsonObject sources = style.value(QStringLiteral("sources")).toObject();
        QVERIFY(!sources.isEmpty());
        for (const QString& sourceId : sources.keys()) {
            const QJsonObject source = sources.value(sourceId).toObject();
            if (source.contains(QStringLiteral("url"))) {
                QVERIFY2(source.value(QStringLiteral("url")).toString().startsWith(QStringLiteral("file://")),
                         qPrintable(sourceId));
            }
        }
#ifdef Q_OS_WIN
        for (const QString id : {QStringLiteral("atlas-terrain"), QStringLiteral("atlas-terrain-tiles")}) {
            const auto source = sources.value(id).toObject();
            if (source.isEmpty()) continue;
            const auto url = source.contains(QStringLiteral("tiles"))
                                 ? source.value(QStringLiteral("tiles")).toArray().first().toString()
                                 : source.value(QStringLiteral("url")).toString();
            const auto file = QUrl::fromPercentEncoding(url.mid(7).toUtf8()).section(QStringLiteral("/{z}"), 0, 0);
            QVERIFY2(QFile::exists(file), qPrintable(file));
        }
#endif
        QVERIFY(!atlas.styleJson().contains(QStringLiteral("http://")));
        QVERIFY(!atlas.styleJson().contains(QStringLiteral("https://")));
        QVERIFY(atlas.attribution().contains(QStringLiteral("GPL-3.0")));
        QVERIFY(atlas.attribution().contains(QStringLiteral("DataV")));
        if (atlas.attribution().contains(QStringLiteral("CHGIS")))
            QVERIFY(atlas.styleJson().contains(QStringLiteral("history-prefecture-border")));
        if (atlas.attribution().contains(QStringLiteral("地形：本地晕渲")))
            QVERIFY(atlas.styleJson().contains(QStringLiteral("history-terrain")));
        if (atlas.styleJson().contains(QStringLiteral("history-prefecture-border"))) {
            atlas.selectFeature(QStringLiteral("prefecture"), QStringLiteral("顺天府"));
            QCOMPARE(atlas.selection().value(QStringLiteral("kind")).toString(), QStringLiteral("州道"));
            QCOMPARE(atlas.selection().value(QStringLiteral("title")).toString(), QStringLiteral("顺天府"));
            QVERIFY(!atlas.selection().value(QStringLiteral("body")).toString().isEmpty());
            QVERIFY(!atlas.selection().value(QStringLiteral("modernProvinces")).toStringList().isEmpty());
            atlas.clearSelection();
        }
        if (QFile::exists(dataDir_ + QStringLiteral("/content/guqin_tracks.json"))) {
            QCOMPARE(atlas.guqinTracks().size(), 5);
            if (atlas.guqinAvailable()) {
                for (const QVariant& value : atlas.guqinTracks())
                    QVERIFY(value.toMap().value(QStringLiteral("url")).toString().startsWith(
                        QStringLiteral("file://")));
            }
        }
    }

    void localeSwitch() {
        AtlasController atlas;
        QString error;
        QVERIFY2(atlas.load(dataDir_, 1415, QSize(1280, 800), &error), qPrintable(error));
        QCOMPARE(atlas.dynastyTitle(), QStringLiteral("明"));
        atlas.setLocale(QStringLiteral("en"));
        QCOMPARE(atlas.locale(), QStringLiteral("en"));
        QCOMPARE(atlas.dynastyTitle(), QStringLiteral("Ming"));
        QVERIFY(atlas.dynastySummary().contains(QStringLiteral("Hongwu")));
        QCOMPARE(atlas.yearLabel(), QStringLiteral("1415 CE"));
        QVERIFY(atlas.eraLabel().contains(QStringLiteral("Yongle")));
        QVERIFY(!atlas.chronicleEvents().isEmpty());
        QVERIFY(!atlas.chronicleEvents().first().toMap().value(QStringLiteral("headlineEn")).toString().isEmpty());
        QVERIFY(!atlas.legendItems().first().toMap().value(QStringLiteral("titleEn")).toString().isEmpty());
        bool foundEnglishPeriod = false;
        for (const QVariant& result : atlas.search(QStringLiteral("Ming"))) {
            const QVariantMap map = result.toMap();
            if (map.value(QStringLiteral("kind")).toString() == QStringLiteral("时期") &&
                map.value(QStringLiteral("label")).toString() == QStringLiteral("Ming"))
                foundEnglishPeriod = true;
        }
        QVERIFY(foundEnglishPeriod);
        bool foundEnglishPerson = false;
        for (const QVariant& result : atlas.search(QStringLiteral("Su Shi"))) {
            const QVariantMap map = result.toMap();
            if (map.value(QStringLiteral("kind")).toString() == QStringLiteral("人物") &&
                map.value(QStringLiteral("label")).toString().contains(QStringLiteral("Su")))
                foundEnglishPerson = true;
        }
        QVERIFY(foundEnglishPerson);
        atlas.openPerson(QStringLiteral("sushi"));
        QVERIFY(atlas.personInfo().value(QStringLiteral("titleEn")).toString().contains(QStringLiteral("Su Shi")));
        QVERIFY(!atlas.personStop().value(QStringLiteral("titleEn")).toString().isEmpty());
        atlas.closePerson();
        atlas.openTopic(QStringLiteral("dufu-763"));
        QVERIFY(atlas.topicInfo().value(QStringLiteral("titleEn")).toString().contains(QStringLiteral("Du Fu")));
        QVERIFY(!atlas.topicInfo().value(QStringLiteral("summaryEn")).toString().isEmpty());
        QVERIFY(!atlas.topicInfo().value(QStringLiteral("places")).toList().first().toMap()
                     .value(QStringLiteral("nameEn")).toString().isEmpty());
        atlas.closeTopic();
        atlas.startQuiz(QStringLiteral("date"));
        QVERIFY(!atlas.quizQuestion().value(QStringLiteral("promptEn")).toString().isEmpty());
        QCOMPARE(atlas.quizQuestion().value(QStringLiteral("optionsEn")).toList().size(),
                 atlas.quizQuestion().value(QStringLiteral("options")).toList().size());
        {
            const QVariantMap question = atlas.quizQuestion();
            const QVariantList options = question.value(QStringLiteral("options")).toList();
            const QString correct = question.value(QStringLiteral("correct")).toString();
            for (int option = 0; option < options.size(); ++option) {
                if (options.at(option).toString() == correct) {
                    atlas.answerQuizOption(option);
                    break;
                }
            }
            QVERIFY(atlas.quizFeedback().contains(QStringLiteral("Correct")));
        }
        atlas.closeQuiz();
        atlas.startQuiz(QStringLiteral("locate"));
        QVERIFY(!atlas.quizQuestion().value(QStringLiteral("promptEn")).toString().isEmpty());
        {
            const QVariantList coord = atlas.quizQuestion().value(QStringLiteral("coord")).toList();
            atlas.submitQuizGuess(coord.at(1).toDouble(), coord.at(0).toDouble());
            QVERIFY(atlas.quizFeedback().contains(QStringLiteral("points")));
        }
        atlas.closeQuiz();
        atlas.setYear(1415);
        atlas.selectFeature(QStringLiteral("region"), QStringLiteral("南直隶"));
        QCOMPARE(atlas.selection().value(QStringLiteral("kind")).toString(), QStringLiteral("Region"));
        QCOMPARE(atlas.selection().value(QStringLiteral("title")).toString(), QStringLiteral("South Zhili"));
        QVERIFY(atlas.selection().value(QStringLiteral("body")).toString().contains(QStringLiteral("Period: Ming")));
        QVERIFY(!atlas.selection().value(QStringLiteral("modernProvinces")).toStringList().isEmpty());
        atlas.clearSelection();
        atlas.selectFeature(QStringLiteral("polity"), QStringLiteral("明"));
        QCOMPARE(atlas.selection().value(QStringLiteral("kind")).toString(), QStringLiteral("Polity"));
        QCOMPARE(atlas.selection().value(QStringLiteral("title")).toString(), QStringLiteral("Ming"));
        QVERIFY(atlas.selection().value(QStringLiteral("body")).toString().contains(QStringLiteral("Role: Main polity")));
        atlas.clearSelection();
        atlas.toggleLocale();
        QCOMPARE(atlas.locale(), QStringLiteral("zh"));
        QCOMPARE(atlas.dynastyTitle(), QStringLiteral("明"));
        QCOMPARE(atlas.yearLabel(), QStringLiteral("公元1415年"));
    }
};

QTEST_GUILESS_MAIN(HistoryControllerTest)

#include "controller_test.moc"
