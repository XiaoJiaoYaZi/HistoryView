#ifndef QMAPNATIVE_H
#define QMAPNATIVE_H

#include <QImage>
#include <QMapNativeTypes>
#include <QMargins>
#include <QObject>
#include <QPointF>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVariantList>

#include <functional>

class QMapNativePrivate;

// This header follows the Qt coding style: https://wiki.qt.io/Qt_Coding_Style

class Q_MAPNATIVE_EXPORT QMapNativeSettings
{
public:
    QMapNativeSettings();

    enum GLContextMode {
        UniqueGLContext = 0,
        SharedGLContext
    };

    enum MapMode {
        Continuous = 0,
        Static
    };

    enum ConstrainMode {
        NoConstrain = 0,
        ConstrainHeightOnly,
        ConstrainWidthAndHeight
    };

    enum ViewportMode {
        DefaultViewport = 0,
        FlippedYViewport
    };

    GLContextMode contextMode() const;
    void setContextMode(GLContextMode);

    MapMode mapMode() const;
    void setMapMode(MapMode);

    ConstrainMode constrainMode() const;
    void setConstrainMode(ConstrainMode);

    ViewportMode viewportMode() const;
    void setViewportMode(ViewportMode);

    quint64 cacheDatabaseMaximumSize() const;
    void setCacheDatabaseMaximumSize(quint64);

    QString cacheDatabasePath() const;
    void setCacheDatabasePath(const QString &);

    QString assetPath() const;
    void setAssetPath(const QString &);

    QString accessToken() const;
    void setAccessToken(const QString &);

    QString apiBaseUrl() const;
    void setApiBaseUrl(const QString &);

    QString localFontFamily() const;
    void setLocalFontFamily(const QString &);

    std::function<std::string(const std::string &)> resourceTransform() const;
    void setResourceTransform(const std::function<std::string(const std::string &)> &);

private:
    GLContextMode m_contextMode;
    MapMode m_mapMode;
    ConstrainMode m_constrainMode;
    ViewportMode m_viewportMode;

    quint64 m_cacheMaximumSize;
    QString m_cacheDatabasePath;
    QString m_assetPath;
    QString m_accessToken;
    QString m_apiBaseUrl;
    QString m_localFontFamily;
    std::function<std::string(const std::string &)> m_resourceTransform;
};

struct Q_MAPNATIVE_EXPORT QMapNativeCameraOptions {
    QVariant center;  // Coordinate
    QVariant anchor;  // QPointF
    QVariant zoom;    // double
    QVariant bearing; // double
    QVariant pitch;   // double
};

class Q_MAPNATIVE_EXPORT QMapNative : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double latitude READ latitude WRITE setLatitude)
    Q_PROPERTY(double longitude READ longitude WRITE setLongitude)
    Q_PROPERTY(double zoom READ zoom WRITE setZoom)
    Q_PROPERTY(double bearing READ bearing WRITE setBearing)
    Q_PROPERTY(double pitch READ pitch WRITE setPitch)
    Q_PROPERTY(QString styleJson READ styleJson WRITE setStyleJson)
    Q_PROPERTY(QString styleUrl READ styleUrl WRITE setStyleUrl)
    Q_PROPERTY(double scale READ scale WRITE setScale)
    Q_PROPERTY(QMapNativeTypes::Coordinate coordinate READ coordinate WRITE setCoordinate)
    Q_PROPERTY(QMargins margins READ margins WRITE setMargins)

public:
    enum MapChange {
        MapChangeRegionWillChange = 0,
        MapChangeRegionWillChangeAnimated,
        MapChangeRegionIsChanging,
        MapChangeRegionDidChange,
        MapChangeRegionDidChangeAnimated,
        MapChangeWillStartLoadingMap,
        MapChangeDidFinishLoadingMap,
        MapChangeDidFailLoadingMap,
        MapChangeWillStartRenderingFrame,
        MapChangeDidFinishRenderingFrame,
        MapChangeDidFinishRenderingFrameFullyRendered,
        MapChangeWillStartRenderingMap,
        MapChangeDidFinishRenderingMap,
        MapChangeDidFinishRenderingMapFullyRendered,
        MapChangeDidFinishLoadingStyle,
        MapChangeSourceDidChange
    };

    enum MapLoadingFailure {
        StyleParseFailure,
        StyleLoadFailure,
        NotFoundFailure,
        UnknownFailure
    };

    // Determines the orientation of the map.
    enum NorthOrientation {
        NorthUpwards, // Default
        NorthRightwards,
        NorthDownwards,
        NorthLeftwards,
    };

    QMapNative(QObject* parent = 0,
              const QMapNativeSettings& = QMapNativeSettings(),
              const QSize& size = QSize(),
              qreal pixelRatio = 1);
    virtual ~QMapNative();

    QString styleJson() const;
    QString styleUrl() const;

    void setStyleJson(const QString &);
    void setStyleUrl(const QString &);

    double latitude() const;
    void setLatitude(double latitude);

    double longitude() const;
    void setLongitude(double longitude);

    double scale() const;
    void setScale(double scale, const QPointF &center = QPointF());

    double zoom() const;
    void setZoom(double zoom);
    void setPrefetchZoomDelta(quint8 delta);

    double minimumZoom() const;
    double maximumZoom() const;

    double bearing() const;
    void setBearing(double degrees);
    void setBearing(double degrees, const QPointF &center);

    double pitch() const;
    void setPitch(double pitch);
    void pitchBy(double pitch);

    NorthOrientation northOrientation() const;
    void setNorthOrientation(NorthOrientation);

    QMapNativeTypes::Coordinate coordinate() const;
    void setCoordinate(const QMapNativeTypes::Coordinate &);
    void setCoordinateZoom(const QMapNativeTypes::Coordinate &, double zoom);

    void jumpTo(const QMapNativeCameraOptions&);
    void flyTo(const QMapNativeCameraOptions&, int durationMs = 1200);

    void setGestureInProgress(bool inProgress);
    // Route Qt desktop mouse gestures in logical map coordinates.
    bool handleDesktopMouseEvent(QEvent*);

    void setTransitionOptions(qint64 duration, qint64 delay = 0);

    void addAnnotationIcon(const QString &name, const QImage &sprite);

    QMapNativeTypes::AnnotationID addAnnotation(const QMapNativeTypes::Annotation &);
    void updateAnnotation(QMapNativeTypes::AnnotationID, const QMapNativeTypes::Annotation &);
    void removeAnnotation(QMapNativeTypes::AnnotationID);

    bool setLayoutProperty(const QString &layer, const QString &property, const QVariant &value);
    bool setPaintProperty(const QString &layer, const QString &property, const QVariant &value);

    bool isFullyLoaded() const;
    bool isCameraChanging() const;

    void moveBy(const QPointF &offset);
    void scaleBy(double scale, const QPointF &center = QPointF());
    void rotateBy(const QPointF &first, const QPointF &second);

    void resize(const QSize &size);

    double metersPerPixelAtLatitude(double latitude, double zoom) const;
    QMapNativeTypes::ProjectedMeters projectedMetersForCoordinate(const QMapNativeTypes::Coordinate &) const;
    QMapNativeTypes::Coordinate coordinateForProjectedMeters(const QMapNativeTypes::ProjectedMeters &) const;
    QPointF pixelForCoordinate(const QMapNativeTypes::Coordinate &) const;
    bool visiblePixelForCoordinate(const QMapNativeTypes::Coordinate &, QPointF &) const;
    bool surfaceCoordinateForPixel(const QPointF &, QMapNativeTypes::Coordinate &) const;
    QMapNativeTypes::Coordinate coordinateForPixel(const QPointF &) const;

    QMapNativeTypes::CoordinateZoom coordinateZoomForBounds(const QMapNativeTypes::Coordinate &sw, QMapNativeTypes::Coordinate &ne) const;
    QMapNativeTypes::CoordinateZoom coordinateZoomForBounds(const QMapNativeTypes::Coordinate &sw, QMapNativeTypes::Coordinate &ne, double bearing, double pitch);

    void setMargins(const QMargins &margins);
    QMargins margins() const;

    void addSource(const QString &sourceID, const QVariantMap& params);
    bool sourceExists(const QString &sourceID);
    void updateSource(const QString &sourceID, const QVariantMap& params);
    void removeSource(const QString &sourceID);

    void addImage(const QString &name, const QImage &sprite);
    void removeImage(const QString &name);

    void addCustomLayer(const QString &id,
        QScopedPointer<QMapNativeTypes::CustomLayerHostInterface>& host,
        const QString& before = QString());
    void addLayer(const QVariantMap &params, const QString& before = QString());
    bool layerExists(const QString &id);
    void removeLayer(const QString &id);

    QVector<QString> layerIds() const;

    // For single-threaded windows. Query after a fully rendered frame.
    QVariantMap indoorFloorState(bool styleChanged = false);
    void selectIndoorFloor(const QString& floorId);
    void setFilter(const QString &layer, const QVariant &filter);
    QVariant getFilter(const QString &layer) const;
    // Must be called after a frame has been rendered. Coordinates are in the
    // map widget's logical pixels, the same space as MapItem mouse events.
    QVariantList queryRenderedFeatures(const QPointF &point, const QStringList &layerIDs);
    // When rendering on a different thread,
    // should be called on the render thread.
    void createRenderer();
    void destroyRenderer();
    void renderWithMarker(const QMapNativeTypes::Coordinate&, const QString& image, float scale);
    void renderWithMarker(const QMapNativeTypes::Coordinate&, const QString& image, float scale, double altitudeOffset);
    // Process-wide. Select before constructing the first map.
    static bool enableVulkanRendering();
    // Render-thread entry point for Qt Quick composition. Size is in physical pixels.
    QImage renderVulkanImage(const QSize &size);

    void setFramebufferObject(quint32 fbo, const QSize &size);

public slots:
    void prepareOpenGLFrame();
    void render();
    void connectionEstablished();

    // Commit changes, load all the resources
    // and renders the map when completed.
    void startStaticRender();

signals:
    void needsRendering();
    void mapChanged(QMapNative::MapChange);
    void mapLoadingFailed(QMapNative::MapLoadingFailure, const QString &reason);
    void copyrightsChanged(const QString &copyrightsHtml);

    void staticRenderFinished(const QString &error);

private:
    Q_DISABLE_COPY(QMapNative)

    QMapNativePrivate *d_ptr;
};

Q_DECLARE_METATYPE(QMapNative::MapChange);
Q_DECLARE_METATYPE(QMapNative::MapLoadingFailure);

#endif // QMAPNATIVE_H
