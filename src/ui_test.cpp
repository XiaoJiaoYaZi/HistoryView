#include <mapnative/util/environment.hpp>
#include "atlas_controller.hpp"
#include "mapitem.hpp"

#include <QDir>
#include <QTimer>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtTest>

class HistoryUiInteractionTest final : public QObject {
    Q_OBJECT

private:
    AtlasController atlas_;
    QQmlEngine engine_;
    QQuickWindow* window_ = nullptr;
    QQuickItem* searchInput_ = nullptr;

    QPoint centerOf(const QQuickItem* item) const {
        return item->mapToScene(QPointF(item->width() / 2.0, item->height() / 2.0)).toPoint();
    }

    static QQuickItem* findItem(QQuickItem* parent, const QString& name) {
        if (parent->objectName() == name) return parent;
        for (auto* child : parent->childItems())
            if (auto* match = findItem(child, name)) return match;
        return nullptr;
    }

    QQuickItem* searchResultAt(int index) const {
        QQuickItem* panel = window_->findChild<QQuickItem*>(QStringLiteral("searchPanel"));
        if (!panel) return nullptr;
        for (QObject* object : panel->findChildren<QObject*>()) {
            if (!QString::fromLatin1(object->metaObject()->className()).contains(QStringLiteral("Repeater")))
                continue;
            QQuickItem* item = nullptr;
            if (QMetaObject::invokeMethod(object, "itemAt", Q_RETURN_ARG(QQuickItem*, item),
                                          Q_ARG(int, index)) &&
                item)
                return item;
        }
        return nullptr;
    }

private slots:
    void initTestCase() {
        QString dataDir = qEnvironmentVariable(MAPNATIVE_ENV_KEY(HISTORY_DATA));
        if (dataDir.isEmpty())
            dataDir = QDir(QDir::currentPath()).filePath(QStringLiteral("history-data/converted"));
        if (!QDir(dataDir).exists(QStringLiteral("manifest.json")))
            QSKIP("history data missing; run: node scripts/convert-jiangshan.cjs");
        QString error;
        atlas_.enableBundledFonts();
        QVERIFY(!atlas_.uiFont().isEmpty());
        QVERIFY2(atlas_.load(dataDir, 1415, QSize(1280, 800), &error), qPrintable(error));

        QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
        QMapNativeSettings settings;
        settings.setCacheDatabasePath(QStringLiteral(":memory:"));
        settings.setLocalFontFamily(atlas_.uiFont());
        MapItem::setDefaultSettings(settings);
        qmlRegisterType<MapItem>("MapNative", 1, 0, "MapItem");
        engine_.rootContext()->setContextProperty(QStringLiteral("atlas"), &atlas_);
        QQmlComponent component(&engine_);
        component.loadUrl(QUrl::fromLocalFile(
            QStringLiteral(MAPNATIVE_HISTORY_QML_DIR "/HistoryWindow.qml")));
        QVERIFY2(component.status() == QQmlComponent::Ready, qPrintable(component.errorString()));
        window_ = qobject_cast<QQuickWindow*>(component.create());
        QVERIFY(window_ != nullptr);
        QVERIFY(QTest::qWaitForWindowExposed(window_));
        // Windows may move the newly shown window to a monitor with a different scale.
        window_->resize(1280, 800);
        QTRY_COMPARE(window_->size(), QSize(1280, 800));
        QTest::qWait(500);
        searchInput_ = window_->findChild<QQuickItem*>(QStringLiteral("searchInput"));
        QVERIFY(searchInput_ != nullptr);
        if (atlas_.guqinAvailable())
            QVERIFY(window_->property("musicReady").toBool());
    }

    void init() {
        atlas_.closePerson();
        atlas_.closeTopic();
        atlas_.closeQuiz();
        atlas_.closePlaceTrace();
        atlas_.clearSelection();
        window_->setProperty("eventsCollapsed", false);
        atlas_.setYear(1415);
        searchInput_->setProperty("text", QString());
        atlas_.setLocale(QStringLiteral("zh"));
        QTest::qWait(50);
    }

    void bundledLettering() {
        const auto* title = window_->findChild<QQuickItem*>(QStringLiteral("dynastyTitle"));
        auto* row = window_->findChild<QQuickItem*>(QStringLiteral("fontModeRow"));
        QVERIFY(title && row);
        QCOMPARE(atlas_.fontMode(), QStringLiteral("historical"));
        QSignalSpy styleChanges(&atlas_, &AtlasController::styleJsonChanged);
        QSignalSpy updates(&atlas_, &AtlasController::layerFontChanged);
        QSet<QString> faces;
        for (const int year : {-403, -214, -100, 100, 250, 300, 383, 500, 605, 741,
                               950, 1100, 1200, 1300, 1450, 1800, 1936, 2026}) {
            atlas_.setYear(year);
            QCOMPARE(atlas_.year(), year);
            QCOMPARE(title->property("font").value<QFont>().family(), atlas_.titleFont());
            faces.insert(atlas_.titleFont());
        }
        QCOMPARE(faces.size(), 9);
        QVERIFY(!updates.isEmpty());
        for (const auto& change : updates) {
            const auto stack = change.at(1).toList();
            QVERIFY(!stack.isEmpty());
            QCOMPARE(stack.last().toString(), atlas_.uiFont());
        }
        atlas_.setYear(-214);
        const auto historical = atlas_.titleFont();
        QVERIFY(historical != atlas_.uiFont());
        window_->setProperty("layerPanelOpen", true);
        QTest::qWait(220);
        QVERIFY(row->isVisible());
        const auto choose = [this, row](int index) {
            const auto point = row->mapToScene(QPointF(row->width() * (index + 0.5) / 3, row->height() / 2));
            QTest::mouseClick(window_, Qt::LeftButton, {}, point.toPoint());
        };
        choose(1);
        QTRY_COMPARE(atlas_.fontMode(), QStringLiteral("classic"));
        const auto classic = atlas_.titleFont();
        QVERIFY(classic != historical && classic != atlas_.uiFont());
        atlas_.setYear(741);
        QCOMPARE(atlas_.titleFont(), classic);
        choose(2);
        QTRY_COMPARE(atlas_.fontMode(), QStringLiteral("modern"));
        QCOMPARE(atlas_.titleFont(), atlas_.uiFont());
        choose(0);
        QTRY_COMPARE(atlas_.fontMode(), QStringLiteral("historical"));
        QVERIFY(atlas_.titleFont() != classic && atlas_.titleFont() != historical);
        atlas_.setLocale(QStringLiteral("en"));
        QCOMPARE(title->property("font").value<QFont>().family(), atlas_.uiFont());
        window_->setProperty("layerPanelOpen", false);
        QCOMPARE(styleChanges.count(), 0);
    }

    void legendFlights() {
        auto* map = window_->findChild<MapItem*>();
        QVERIFY(map);
        atlas_.setYear(1259);
        QTest::qWait(100);
        for (const QString name : {"legendBadge", "legendNeighbors", "legendPasses", "legendRoute0",
                                   "legendRoute0", "legendPolity0", "legendPhase0"}) {
            auto* item = findItem(window_->contentItem(), name);
            QVERIFY2(item && item->isVisible(), qPrintable(name));
            map->flyTo(0, 0, 3, 0);
            QTest::qWait(60);
            QTest::mouseClick(window_, Qt::LeftButton, {}, centerOf(item));
            QVERIFY2(qAbs(map->longitude()) < 1, qPrintable(name));
            QTRY_VERIFY_WITH_TIMEOUT(qAbs(map->longitude()) > 1, 1200);
            QTest::qWait(100);
            QVERIFY2(qAbs(map->longitude()) > 1, qPrintable(name));
        }
        QVERIFY(atlas_.year() < 1259);
        map->flyTo(35, 105, 3, 0);
        atlas_.clearSelection();
    }

    void milestoneFlightFrames() {
        auto* map = window_->findChild<MapItem*>();
        QVERIFY(map);
        QTRY_VERIFY(map->isLoaded());
        QObject observer;
        connect(&atlas_, &AtlasController::sourceUpdated, &observer, [map](const QString& id, const QVariantMap& params) {
            map->updateSourceData(id, params);
        });
        const int late = int(atlas_.chronicleEvents().size()) - 2;
        for (int index : {0, late, 0}) {
            QElapsedTimer timer;
            timer.start();
            QList<qint64> frames;
            QMutex mutex;
            QObject frameObserver;
            const auto connection = connect(window_, &QQuickWindow::frameSwapped, &frameObserver, [&] {
                QMutexLocker locker(&mutex);
                frames.append(timer.elapsed());
            }, Qt::DirectConnection);
            QVERIFY(QMetaObject::invokeMethod(window_, "selectChronicleEvent", Q_ARG(QVariant, QVariant(index))));
            QEventLoop loop;
            QTimer::singleShot(1500, &loop, &QEventLoop::quit);
            loop.exec();
            disconnect(connection);
            QMutexLocker locker(&mutex);
            QCOMPARE(atlas_.activeMilestoneIndex(), index);
            QVERIFY(frames.size() > 2);
            qint64 last = 0, peak = 0, at = 0;
            for (auto t : frames) {
                if (t - last > peak) { peak = t - last; at = last; }
                last = t;
            }
            qint64 swapPeak = 0, previous = 0;
            for (auto t : frames) {
                if (t >= 240 && previous < 550) swapPeak = qMax(swapPeak, t - previous);
                previous = t;
            }
            qInfo() << "swap" << swapPeak << atlas_.year() << frames.size() << "frames; max gap" << peak << "ms at" << at;
        }
        atlas_.setYear(1415);
    }

    void milestoneMapSwitch() {
        auto* map = window_->findChild<MapItem*>();
        QVERIFY(map);
        QTRY_VERIFY(map->isLoaded());
        QObject observer;
        int updates = 0;
        connect(&atlas_, &AtlasController::sourceUpdated, &observer, [&](const QString& id, const QVariantMap& params) {
            ++updates;
            map->updateSourceData(id, params);
        });
        const auto events = atlas_.chronicleEvents();
        QVERIFY(events.size() > 1);
        const auto initial = atlas_.snapshotKey();
        for (int index : {0, int(events.size() - 2), 0}) {
            updates = 0;
            QElapsedTimer elapsed;
            elapsed.start();
            atlas_.openMilestone(index);
            qInfo() << "milestone" << atlas_.year() << atlas_.snapshotKey() << updates << "updates in" << elapsed.elapsed() << "ms";
            QCOMPARE(atlas_.activeMilestoneIndex(), index);
            QCOMPARE(atlas_.year(), events.at(index).toMap().value("year").toInt());
            QTest::qWait(220);
        }
        QVERIFY(atlas_.snapshotKey() != initial);
        atlas_.setYear(1415);
    }

    void milestoneTracksGlobe() {
        auto* map = window_->findChild<MapItem*>();
        QVERIFY(map);
        QTRY_VERIFY(map->isLoaded());
        const auto coord = atlas_.activeMilestone().value(QStringLiteral("coord")).toList();
        QCOMPARE(coord.size(), 2);
        const auto visible = [this] { return window_->property("milestoneVisible").toBool(); };
        const auto anchor = [this] { return window_->property("milestonePixel").toList(); };
        // The expected landmark pixels below are for a 1280x800 logical viewport.
        window_->resize(1280, 800);
        auto* close = window_->findChild<QQuickItem*>("closeEvents");
        auto* open = window_->findChild<QQuickItem*>("openEvents");
        auto* dock = window_->findChild<QQuickItem*>("readingDock");
        auto* marker = window_->findChild<QQuickItem*>("milestoneMarker");
        QVERIFY(close && open && dock && marker);
        QTRY_VERIFY(close->isVisible());
        QTest::mouseClick(window_, Qt::LeftButton, {}, centerOf(close));
        QTRY_VERIFY(open->isVisible() && !dock->isVisible() && !marker->isVisible());
        QTRY_COMPARE(map->width(), 1280.0);
        QTRY_COMPARE(map->height(), 800.0);
        map->flyTo(0, 165, 2.35, 0);
        // 1415 opens the 1413 Guiyang event. The old flattened depth put
        // the pin at (193, 137), outside the globe in this 1280x800 view.
        QTRY_VERIFY(visible() && qAbs(anchor().value(0).toDouble() - 285) < 3 &&
                    qAbs(anchor().value(1).toDouble() - 192) < 3);
        QTest::mouseClick(window_, Qt::LeftButton, {}, centerOf(open));
        QTRY_VERIFY(dock->isVisible() && map->width() < dock->x());
        const auto connected = [&] {
            if (!marker->isVisible() || anchor().size() != 2) return false;
            const QPointF pin(anchor()[0].toDouble(), anchor()[1].toDouble());
            return QLineF(pin, marker->mapToItem(map, marker->boundingRect().center())).length() < 1;
        };
        QTRY_VERIFY(connected());
        map->centerOn(0, -75);
        QTRY_VERIFY(!visible() && anchor().isEmpty() && !marker->isVisible());
        QVERIFY(dock->isVisible());
        map->centerOn(coord[1].toDouble(), coord[0].toDouble());
        QTRY_VERIFY(visible() && qAbs(anchor().value(0).toDouble() - map->width() / 2) < 1 &&
                    qAbs(anchor().value(1).toDouble() - map->height() / 2) < 1);
        QTRY_VERIFY(connected());

        // Check the moving frames, not only the final resting position.
        auto mouse = [&](QEvent::Type type, int x) {
            const QPoint pos(x, 450);
            QMouseEvent event(type, pos, window_->mapToGlobal(pos),
                              type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                              type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, {});
            QCoreApplication::sendEvent(map, &event);
        };
        mouse(QEvent::MouseButtonPress, 500);
        for (int x : {520, 540, 560}) {
            QTest::qWait(20);
            mouse(QEvent::MouseMove, x);
        }
        mouse(QEvent::MouseButtonRelease, 560);
        int moving = 0;
        bool aligned = true;
        double last = anchor().value(0).toDouble();
        QObject observer;
        connect(map, &MapItem::projectionFrameChanged, &observer, [&] {
            const auto projected = map->visiblePixelForCoordinate(coord[1].toDouble(), coord[0].toDouble());
            const double x = projected.value(0).toDouble();
            if (x > last + 0.01) ++moving;
            aligned &= connected() && projected == anchor() && x >= last - 0.1;
            last = x;
        });
        QTest::qWait(650);
        qInfo() << "Coasting frames" << moving << "aligned" << aligned;
        QVERIFY(moving >= 2);
        QVERIFY(aligned);
    }

    void searchInputAndResultClick() {
        searchInput_->setProperty("text", QStringLiteral("苏轼"));
        QTRY_VERIFY(window_->property("searchResults").toList().size() > 0);
        const QVariantList results = window_->property("searchResults").toList();
        QCOMPARE(results.first().toMap().value(QStringLiteral("kind")).toString(), QStringLiteral("人物"));
        QCOMPARE(results.first().toMap().value(QStringLiteral("label")).toString(), QStringLiteral("苏轼"));
        QQuickItem* resultItem = nullptr;
        QTRY_VERIFY((resultItem = searchResultAt(0)) != nullptr);
        window_->requestActivate();
        QTest::qWait(100);
        QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, centerOf(resultItem));
        QTRY_VERIFY(atlas_.personActive());
        QTRY_COMPARE(searchInput_->property("text").toString(), QString());
    }

    void ctrlKAndEscape() {
        window_->requestActivate();
        QTest::qWait(100);
        QTest::keyClick(window_, Qt::Key_K, Qt::ControlModifier);
        QTRY_VERIFY(searchInput_->hasActiveFocus());
        searchInput_->setProperty("text", QStringLiteral("明"));
        QTRY_VERIFY(window_->property("searchResults").toList().size() > 0);
        QTest::keyClick(window_, Qt::Key_Escape);
        QTRY_COMPARE(searchInput_->property("text").toString(), QString());
        QTRY_VERIFY(!searchInput_->hasActiveFocus());
    }

    void searchModernCityAcrossPeriods() {
        if (!atlas_.attribution().contains("OpenStreetMap")) QSKIP("optional modern reference atlas");
        auto* map = window_->findChild<MapItem*>();
        QVERIFY(map);
        QTRY_VERIFY(map->isLoaded());
        atlas_.setYear(250);
        auto* toggle = findItem(window_->contentItem(), "layer-toggle-modernProvinces");
        QVERIFY(toggle);
        QVERIFY(!toggle->parentItem()->property("checked").toBool());
        searchInput_->setProperty("text", QStringLiteral("深圳市"));
        QQuickItem* item = nullptr;
        QTRY_VERIFY((item = searchResultAt(0)) != nullptr);
        window_->requestActivate();
        QTest::qWait(100);
        QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, centerOf(item));
        QTRY_COMPARE(atlas_.year(), 2026);
        QTRY_VERIFY(toggle->parentItem()->property("checked").toBool());
        QTRY_COMPARE(atlas_.selection().value("title").toString(), QStringLiteral("深圳市"));
        QTRY_VERIFY_WITH_TIMEOUT(qAbs(map->longitude() - 114.06) < 0.4 && qAbs(map->latitude() - 22.55) < 0.4, 5000);
        atlas_.setYear(1948);
        QTRY_VERIFY(!toggle->parentItem()->property("checked").toBool());
    }

    void searchModernEventAcrossPeriods() {
        auto* map = window_->findChild<MapItem*>();
        QVERIFY(map);
        QTRY_VERIFY(map->isLoaded());
        atlas_.setYear(1948);
        const QString previous = atlas_.snapshotKey();
        QVERIFY(previous != "s_prc");
        searchInput_->setProperty("text", QStringLiteral("嫦娥六号"));
        QTRY_VERIFY(!window_->property("searchResults").toList().isEmpty());
        QCOMPARE(window_->property("searchResults").toList().first().toMap().value("year").toInt(), 2024);
        QQuickItem* item = nullptr;
        QTRY_VERIFY((item = searchResultAt(0)) != nullptr);
        window_->requestActivate();
        QTest::qWait(100);
        QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, centerOf(item));
        QTRY_COMPARE(atlas_.year(), 2024);
        QCOMPARE(atlas_.snapshotKey(), QStringLiteral("s_prc"));
        QCOMPARE(atlas_.activeMilestone().value("site").toString(), QStringLiteral("四子王旗"));
        QTRY_VERIFY_WITH_TIMEOUT(qAbs(map->longitude() - 111.7) < 0.1 && qAbs(map->latitude() - 41.5) < 0.1, 4000);
        QTRY_VERIFY(window_->property("milestoneVisible").toBool());
        atlas_.setYear(2026);
        auto* list = window_->findChild<QQuickItem*>("eventList");
        QVERIFY(list);
        QTRY_VERIFY(list->property("atYEnd").toBool());
        atlas_.setYear(1949);
        QCOMPARE(atlas_.activeMilestone().value("year").toInt(), 1949);
        atlas_.setYear(1948);
        QCOMPARE(atlas_.snapshotKey(), previous);
        QVERIFY(atlas_.activeMilestone().value("year").toInt() < 1949);
    }

    void searchTopicAndEventResults() {
        searchInput_->setProperty("text", QStringLiteral("杜甫"));
        QTRY_VERIFY(window_->property("searchResults").toList().size() > 0);
        const QVariantList topicResults = window_->property("searchResults").toList();
        int topicIndex = -1;
        for (int i = 0; i < topicResults.size(); ++i) {
            if (topicResults.at(i).toMap().value(QStringLiteral("kind")).toString() == QStringLiteral("专题")) {
                topicIndex = i;
                QCOMPARE(topicResults.at(i).toMap().value(QStringLiteral("topicSlug")).toString(),
                         QStringLiteral("dufu-763"));
                break;
            }
        }
        QVERIFY(topicIndex >= 0);
        QQuickItem* resultItem = nullptr;
        QTRY_VERIFY((resultItem = searchResultAt(topicIndex)) != nullptr);
        window_->requestActivate();
        QTest::qWait(100);
        QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, centerOf(resultItem));
        QTRY_VERIFY(atlas_.topicActive());
        QVERIFY(atlas_.topicInfo().value(QStringLiteral("title")).toString().contains(QStringLiteral("杜甫")));
        atlas_.closeTopic();
        QTest::qWait(50);

        searchInput_->setProperty("text", QStringLiteral("sanjiafenjin"));
        QTRY_VERIFY(window_->property("searchResults").toList().size() > 0);
        const QVariantList eventResults = window_->property("searchResults").toList();
        int eventIndex = -1;
        for (int i = 0; i < eventResults.size(); ++i) {
            if (eventResults.at(i).toMap().value(QStringLiteral("kind")).toString() == QStringLiteral("事件")) {
                eventIndex = i;
                break;
            }
        }
        QVERIFY(eventIndex >= 0);
        QTRY_VERIFY((resultItem = searchResultAt(eventIndex)) != nullptr);
        window_->requestActivate();
        QTest::qWait(100);
        QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, centerOf(resultItem));
        QTRY_COMPARE(atlas_.year(), -403);
    }

    void timelineKeyboardShortcuts() {
        window_->requestActivate();
        QTest::qWait(100);
        const int baseYear = atlas_.year();
        QTest::keyClick(window_, Qt::Key_Right);
        QTRY_VERIFY(atlas_.year() != baseYear);
        const int steppedYear = atlas_.year();
        QTest::keyClick(window_, Qt::Key_Right, Qt::ShiftModifier);
        QTRY_COMPARE(atlas_.year(), steppedYear + 10);
        QTest::keyClick(window_, Qt::Key_Space);
        QTRY_VERIFY(atlas_.isPlaying());
        QTest::keyClick(window_, Qt::Key_Space);
        QTRY_VERIFY(!atlas_.isPlaying());
    }

    void eventSiteTrace() {
        auto* map = window_->findChild<MapItem*>();
        auto* events = window_->findChild<QQuickItem*>("chroniclePanel");
        auto* trace = window_->findChild<QQuickItem*>("placeTracePanel");
        auto* close = window_->findChild<QQuickItem*>("traceClose");
        auto* marker = window_->findChild<QQuickItem*>("milestoneMarker");
        QVERIFY(map && events && trace && close && marker);
        const QSizeF before = map->size();
        const int next = atlas_.activeMilestoneIndex() + 1;
        const auto event = atlas_.chronicleEvents().at(next).toMap();
        const auto name = QStringLiteral("eventRow%1").arg(next);
        QTRY_VERIFY(findItem(events, name));
        QTest::mouseClick(window_, Qt::LeftButton, {}, centerOf(findItem(events, name)));
        QTRY_COMPARE(atlas_.activeMilestoneIndex(), next);
        QCOMPARE(atlas_.year(), event.value("year").toInt());
        QTRY_VERIFY(!window_->property("milestoneSwitching").toBool());
        auto* site = findItem(findItem(events, name), "eventSite");
        QVERIFY(site && site->isVisible());
        QTest::mouseClick(window_, Qt::LeftButton, {}, centerOf(site));
        QTRY_VERIFY(trace->isVisible() && !events->isVisible());
        QCOMPARE(map->size(), before);
        const auto coord = event.value("coord").toList();
        QCOMPARE(atlas_.placeTrace().value("longitude").toDouble(), coord[0].toDouble());
        QCOMPARE(atlas_.placeTrace().value("latitude").toDouble(), coord[1].toDouble());
        QTRY_VERIFY(marker->isVisible() && QLineF(centerOf(marker), centerOf(map)).length() < 2);
        QTest::mouseClick(window_, Qt::LeftButton, {}, centerOf(close));
        QTRY_VERIFY(!trace->isVisible() && events->isVisible());
        QCOMPARE(atlas_.activeMilestoneIndex(), next);
        QCOMPARE(map->size(), before);
    }

    void responsiveLayout() {
        const auto* tabs = window_->findChild<QQuickItem*>(QStringLiteral("atlasTabs"));
        const auto* search = window_->findChild<QQuickItem*>(QStringLiteral("searchBox"));
        const auto* timeline = window_->findChild<QQuickItem*>(QStringLiteral("atlasTimeline"));
        const auto* title = window_->findChild<QQuickItem*>(QStringLiteral("dynastyTitle"));
        const auto* events = window_->findChild<QQuickItem*>("chroniclePanel");
        const auto* map = window_->findChild<MapItem*>();
        const auto* close = window_->findChild<QQuickItem*>("closeEvents");
        const auto* card = window_->findChild<QQuickItem*>(QStringLiteral("titleCard"));
        const auto* trace = window_->findChild<QQuickItem*>(QStringLiteral("placeTracePanel"));
        QVERIFY(tabs && search && timeline && title && map && events && close && card && trace);
        QSignalSpy styles(&atlas_, &AtlasController::styleJsonChanged);
        QSignalSpy sizes(&atlas_, &AtlasController::layerTextSizeChanged);
        const auto rect = [](const QQuickItem* item) { return item->mapRectToScene(item->boundingRect()); };
        struct View { int width, height, body; };
        for (const auto view : {View{390, 844, 15}, View{844, 390, 14}, View{320, 568, 15}, View{568, 320, 14},
                                View{768, 1024, 16}, View{1024, 768, 16}, View{1280, 800, 14}}) {
            window_->resize(view.width, view.height);
            QTRY_COMPARE(window_->size(), QSize(view.width, view.height));
            QTRY_COMPARE(window_->contentItem()->size(), QSizeF(view.width, view.height));
            QTRY_COMPARE(atlas_.bodySize(), view.body);
            QCOMPARE(searchInput_->property("font").value<QFont>().pixelSize(), view.body);
            QCOMPARE(timeline->property("textSize").toInt(), view.body);
            QCOMPARE(tabs->isVisible(), view.width < 1200);
            QCOMPARE(timeline->property("compact").toBool(), tabs->isVisible());
            QCOMPARE(atlas_.year(), 1415);
            QTRY_VERIFY(events->isVisible());
            const auto pane = rect(events);
            QVERIFY(pane.bottom() < rect(timeline).top());
            QVERIFY(!pane.intersects(rect(map)));
            if (view.width < 540) {
                QVERIFY(rect(map).bottom() < pane.top());
                QCOMPARE(map->width(), view.width);
            } else {
                QVERIFY(rect(map).right() < pane.left());
                QCOMPARE(map->height(), view.height);
            }
            if (tabs->isVisible()) {
                QVERIFY(!rect(tabs).intersects(rect(search)));
                QVERIFY(rect(tabs).right() <= view.width && rect(tabs).left() >= 0);
                QVERIFY(pane.top() > rect(tabs).bottom());
                window_->setProperty("sheet", QStringLiteral("era"));
                QTRY_VERIFY(title->isVisible());
                QVERIFY(rect(title).top() >= rect(tabs).bottom());
                QVERIFY(rect(card).bottom() < rect(timeline).top());
                window_->setProperty("sheet", QString());
            }
            atlas_.openPlaceTraceAt(22.5431, 114.0579);
            QTRY_VERIFY(trace->isVisible() && !events->isVisible());
            QCOMPARE(rect(trace), pane);
            QVERIFY(!rect(trace).intersects(rect(map)));
            atlas_.closePlaceTrace();
            QTRY_VERIFY(events->isVisible());
            QTest::mouseClick(window_, Qt::LeftButton, {}, centerOf(close));
            QTRY_COMPARE(map->size(), QSizeF(view.width, view.height));
            window_->setProperty("eventsCollapsed", false);
            QTRY_COMPARE(rect(events), pane);
        }
        QVERIFY(!sizes.isEmpty());
        QCOMPARE(styles.size(), 0);
    }

    void resizePreservesState() {
        atlas_.openPerson(QStringLiteral("sushi"));
        QTRY_VERIFY(atlas_.personActive());
        const int year = atlas_.year();
        const int stopIndex = atlas_.personStopIndex();
        window_->resize(900, 650);
        QTest::qWait(150);
        QCOMPARE(window_->width(), 900);
        QCOMPARE(atlas_.year(), year);
        QCOMPARE(atlas_.personStopIndex(), stopIndex);
        QVERIFY(atlas_.personActive());
        window_->resize(1280, 800);
        QTest::qWait(150);
        QCOMPARE(window_->width(), 1280);
        QVERIFY(atlas_.personActive());
    }

};

QTEST_MAIN(HistoryUiInteractionTest)

#include "ui_test.moc"
