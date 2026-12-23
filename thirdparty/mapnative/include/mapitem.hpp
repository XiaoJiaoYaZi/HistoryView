#ifndef MAPITEM_HPP
#define MAPITEM_HPP

#include <QAtomicInt>
#include <QMapNative>
#include <QPointF>
#include <QQuickItem>
#include <QSharedPointer>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class MapRenderer;
class QMouseEvent;
class QTouchEvent;
class QWheelEvent;

// A Qt Quick item that shows a QMapNative map.
//
// The map itself is a QObject that lives on the GUI thread (all camera/style
// changes happen there), and only QMapNative::render() / setFramebufferObject()
// run on the scene graph render thread, which is the split QMapNative documents
// for render-thread integration (see qmapnative.hpp, "createRenderer").
//
// The item is meant to be declared directly in QML:
//
//     import MapNative 1.0
//     MapItem {
//         anchors.fill: parent
//         latitude: 60.17
//         longitude: 24.94
//         zoom: 14
//     }
class MapItem : public QQuickItem
{
    Q_OBJECT

    Q_PROPERTY(double latitude READ latitude WRITE setLatitude NOTIFY latitudeChanged)
    Q_PROPERTY(double longitude READ longitude WRITE setLongitude NOTIFY longitudeChanged)
    Q_PROPERTY(double zoom READ zoom WRITE setZoom NOTIFY zoomChanged)
    Q_PROPERTY(double bearing READ bearing WRITE setBearing NOTIFY bearingChanged)
    Q_PROPERTY(double pitch READ pitch WRITE setPitch NOTIFY pitchChanged)
    Q_PROPERTY(QString styleUrl READ styleUrl WRITE setStyleUrl NOTIFY styleUrlChanged)
    Q_PROPERTY(QString styleJson READ styleJson WRITE setStyleJson NOTIFY styleJsonChanged)
    Q_PROPERTY(QString styleName READ styleName NOTIFY styleNameChanged)
    Q_PROPERTY(bool loaded READ isLoaded NOTIFY loadedChanged)
    Q_PROPERTY(bool consumeDoubleClick READ consumeDoubleClick WRITE setConsumeDoubleClick NOTIFY consumeDoubleClickChanged)
    Q_PROPERTY(QString copyrights READ copyrights NOTIFY copyrightsChanged)

public:
    explicit MapItem(QQuickItem *parent = nullptr);

    // Settings are process wide because QML instantiates the item itself.
    // Call before the QML engine loads the scene.
    static void setDefaultSettings(const QMapNativeSettings &settings);
    static QMapNativeSettings defaultSettings();
    static QMapNativeSettings desktopSettings();

    QSGNode *updatePaintNode(QSGNode *, UpdatePaintNodeData *) override;

    double latitude() const;
    void setLatitude(double latitude);

    double longitude() const;
    void setLongitude(double longitude);

    double zoom() const;
    void setZoom(double zoom);

    double bearing() const;
    void setBearing(double bearing);

    double pitch() const;
    void setPitch(double pitch);

    QString styleUrl() const;
    void setStyleUrl(const QString &url);

    QString styleJson() const;
    void setStyleJson(const QString &json);

    QString styleName() const;

    bool isLoaded() const;
    bool consumeDoubleClick() const { return m_consumeDoubleClick; }
    void setConsumeDoubleClick(bool consume);
    QString copyrights() const;

    Q_INVOKABLE void zoomBy(double delta);
    Q_INVOKABLE void zoomByAt(double delta, double x, double y);
    Q_INVOKABLE void panBy(double dx, double dy);
    Q_INVOKABLE void centerOn(double latitude, double longitude);
    Q_INVOKABLE void flyTo(double latitude, double longitude, double zoom, int durationMs = 1200);
    Q_INVOKABLE void resetNorth();
    Q_INVOKABLE void nextStyle();
    // Historical-atlas helpers: push a new GeoJSON payload into an existing
    // source and toggle layer visibility without reloading the whole style.
    Q_INVOKABLE bool updateSourceData(const QString &sourceId, const QVariantMap &params);
    Q_INVOKABLE bool setLayerVisibility(const QString &layerId, bool visible);
    Q_INVOKABLE bool setLayerLayoutProperty(const QString &layerId, const QString &property,
                                            const QVariant &value);
    Q_INVOKABLE QVariantList queryRenderedFeatures(double x, double y, const QStringList &layerIDs);
    Q_INVOKABLE QVariantList coordinateForPixel(double x, double y);
    Q_INVOKABLE QVariantList pixelForCoordinate(double latitude, double longitude);
    Q_INVOKABLE QVariantList visiblePixelForCoordinate(double latitude, double longitude);
    Q_INVOKABLE bool surfaceContains(const QRectF &rect) const;
    Q_INVOKABLE void fitBounds(double west, double south, double east, double north);
    Q_INVOKABLE void flyToBounds(double west, double south, double east, double north,
                                 int durationMs, double left, double top,
                                 double right, double bottom);

    // Number of frames the render thread has drawn, queried by the QML HUD to
    // derive an FPS figure without touching per-frame state from two threads.
    Q_INVOKABLE int renderedFrames() const;

signals:
    void latitudeChanged();
    void longitudeChanged();
    void zoomChanged();
    void bearingChanged();
    void pitchChanged();
    void styleUrlChanged();
    void styleJsonChanged();
    void styleNameChanged();
    void loadedChanged();
    void copyrightsChanged();

    // Forwarded from QMapNative so QML can react to loading progress/failures.
    void mapChanged(int change);
    void projectionFrameChanged();
    void mapLoadingFailed(int failure, const QString &message);
    void mapClicked(double x, double y);
    void mapDoubleClicked(double x, double y);
    void mapHovered(double x, double y);
    void mapHoverLeft();
    void consumeDoubleClickChanged();

protected:
    void componentComplete() override;
    void updatePolish() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

    bool event(QEvent*) override;
    void touchEvent(QTouchEvent *event) override;

private:
    friend class MapRenderer;
    QQuickItem *m_glSurface = nullptr;

    void ensureMap();
    void syncSize();
    void requestRender();
    void applyCamera();
    void refreshCamera();
    void setLoaded(bool loaded);
    void updateCopyrights(const QString &html);

    QSharedPointer<QMapNative> m_map;

    QString m_styleUrl;
    QString m_styleJson;
    QString m_styleName;
    QString m_copyrights;
    int m_styleIndex = -1;

    double m_latitude = 60.170448;  // Helsinki, same default as the widget app.
    double m_longitude = 24.942046;
    double m_zoom = 14.0;
    double m_bearing = 0.0;
    double m_pitch = 0.0;
    qreal m_pixelRatio = 1.0;
    bool m_loaded = false;
    QPointF m_pressPos;
    bool m_pressActive = false;
    bool m_consumeDoubleClick = false;

    // Written by the render thread (where mapnative::Renderer draws), read by QML.
    QSharedPointer<QAtomicInt> m_frames = QSharedPointer<QAtomicInt>::create(0);


    QPointF m_touchPositions[2];
    bool m_touchActive[2] = {false, false};
};

#endif // MAPITEM_HPP
