#include <mapnative/util/environment.hpp>
#include "atlas_controller.hpp"

#include <QDir>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtTest>

class TimelineInteractionTest final : public QObject {
    Q_OBJECT

private:
    AtlasController atlas_;
    QQmlEngine engine_;
    QQuickWindow window_;
    QQuickItem* timeline_ = nullptr;

    QQuickItem* namedItem(const char* name) const {
        return timeline_ ? timeline_->findChild<QQuickItem*>(QString::fromLatin1(name)) : nullptr;
    }

    QPoint centerOf(QQuickItem* item) const {
        return item->mapToScene(QPointF(item->width() / 2.0, item->height() / 2.0)).toPoint();
    }

private slots:
    void initTestCase() {
        QString dataDir = qEnvironmentVariable(MAPNATIVE_ENV_KEY(HISTORY_DATA));
        if (dataDir.isEmpty())
            dataDir = QDir(QDir::currentPath()).filePath(QStringLiteral("history-data/converted"));
        if (!QDir(dataDir).exists(QStringLiteral("manifest.json")))
            QSKIP("history data missing; run: node scripts/convert-jiangshan.cjs");
        QString error;
        QVERIFY2(atlas_.load(dataDir, 1415, QSize(1000, 128), &error), qPrintable(error));

        QQmlComponent component(&engine_);
        component.loadUrl(QUrl::fromLocalFile(
            QStringLiteral(MAPNATIVE_HISTORY_QML_DIR "/Timeline.qml")));
        QVERIFY2(component.status() == QQmlComponent::Ready, qPrintable(component.errorString()));
        timeline_ = qobject_cast<QQuickItem*>(component.createWithInitialProperties(
            {{QStringLiteral("controller"), QVariant::fromValue<QObject*>(&atlas_)}}));
        QVERIFY(timeline_ != nullptr);
        timeline_->setWidth(1000);
        timeline_->setHeight(128);
        timeline_->setParentItem(window_.contentItem());
        window_.resize(1000, 128);
        window_.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window_));
        QTest::qWait(100);
    }

    void cleanupTestCase() {
        delete timeline_;
        timeline_ = nullptr;
    }

    void init() {
        atlas_.setYear(1415);
        timeline_->setProperty("viewStart", 0.0);
        timeline_->setProperty("viewEnd", 1.0);
        QTest::qWait(30);
    }

    void playbackAndSpeedButtons() {
        QQuickItem* play = namedItem("timelinePlayArea");
        QQuickItem* speed = namedItem("timelineSpeedArea");
        QVERIFY(play);
        QVERIFY(speed);
        QTest::mouseClick(&window_, Qt::LeftButton, Qt::NoModifier, centerOf(play));
        QTRY_VERIFY(atlas_.isPlaying());
        QTest::mouseClick(&window_, Qt::LeftButton, Qt::NoModifier, centerOf(play));
        QTRY_VERIFY(!atlas_.isPlaying());
        QTest::mouseClick(&window_, Qt::LeftButton, Qt::NoModifier, centerOf(speed));
        QTRY_COMPARE(atlas_.playSpeed(), 2.0);
    }

    void fullWidthTrackAndControlsAbove() {
        QQuickItem* track = namedItem("timelineTrackMouse");
        QQuickItem* bubble = namedItem("timelineYearBubble");
        QQuickItem* yearBox = namedItem("timelineYearInputBox");
        QQuickItem* play = namedItem("timelinePlayArea");
        QQuickItem* speed = namedItem("timelineSpeedArea");
        QVERIFY(track);
        QVERIFY(bubble);
        QVERIFY(yearBox);
        QVERIFY(play);
        QVERIFY(speed);

        QCOMPARE(track->mapToItem(timeline_, QPointF(0, 0)).x(), 18.0);
        QCOMPARE(track->mapToItem(timeline_, QPointF(0, 0)).y(), 74.0);
        QVERIFY(qAbs(track->width() - (timeline_->width() - 36.0)) < 0.01);
        QVERIFY(bubble->y() + bubble->height() <= track->mapToItem(timeline_, QPointF(0, 0)).y());

        const auto topInTimeline = [this](QQuickItem* item) {
            return item->mapToItem(timeline_, QPointF(0, 0)).y();
        };
        QVERIFY(topInTimeline(play) + play->height() <= bubble->y());
        QVERIFY(topInTimeline(speed) + speed->height() <= bubble->y());
        QVERIFY(topInTimeline(yearBox) + yearBox->height() <= bubble->y());
    }

    void trackClickSelectsYear() {
        QQuickItem* track = namedItem("timelineTrackMouse");
        QVERIFY(track);
        QVariant expected;
        QVERIFY(QMetaObject::invokeMethod(timeline_, "yearForProgress", Q_RETURN_ARG(QVariant, expected),
                                          Q_ARG(QVariant, 0.75)));
        const QPoint point = track->mapToScene(
            QPointF(track->width() * 0.75, track->height() / 2.0)).toPoint();
        QTest::mouseClick(&window_, Qt::LeftButton, Qt::NoModifier, point);
        QTRY_VERIFY(qAbs(atlas_.year() - expected.toInt()) <= 3);
    }

    void wheelZoomAndDoubleClickReset() {
        QQuickItem* track = namedItem("timelineTrackMouse");
        QObject* pinch = timeline_->findChild<QObject*>(QStringLiteral("timelinePinch"));
        QVERIFY(track);
        QVERIFY(pinch);
        const QPoint point = centerOf(track);
        QTest::wheelEvent(&window_, point, QPoint(0, 120));
        QTRY_VERIFY(timeline_->property("viewEnd").toDouble() -
                        timeline_->property("viewStart").toDouble() < 0.999999);
        QTest::mouseDClick(&window_, Qt::LeftButton, Qt::NoModifier, point);
        QTRY_VERIFY(timeline_->property("viewStart").toDouble() < 0.001);
        QTRY_VERIFY(timeline_->property("viewEnd").toDouble() > 0.999);
    }

    void dragHandleAdjustsView() {
        QQuickItem* track = namedItem("timelineTrackMouse");
        QVERIFY(track);
        const QPoint center = centerOf(track);
        QTest::wheelEvent(&window_, center, QPoint(0, 120));
        QTRY_VERIFY(timeline_->property("viewEnd").toDouble() -
                        timeline_->property("viewStart").toDouble() < 0.999999);
        const double endBefore = timeline_->property("viewEnd").toDouble();
        const QPoint start = track->mapToScene(QPointF(5, track->height() / 2.0)).toPoint();
        const QPoint end = track->mapToScene(QPointF(70, track->height() / 2.0)).toPoint();
        QTest::mousePress(&window_, Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(&window_, end);
        QTest::qWait(100);
        QTest::mouseRelease(&window_, Qt::LeftButton, Qt::NoModifier, end);
        QTRY_VERIFY(timeline_->property("viewStart").toDouble() > 0.0001);
        QVERIFY(qAbs(timeline_->property("viewEnd").toDouble() - endBefore) < 1e-6);
    }
};

QTEST_MAIN(TimelineInteractionTest)

#include "timeline_test.moc"
