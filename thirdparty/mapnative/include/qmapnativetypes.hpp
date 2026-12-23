#ifndef QMAPNATIVETYPES_H
#define QMAPNATIVETYPES_H

#include <QColor>
#include <QPair>
#include <QString>
#include <QVariant>
#include <QVector>

// This header follows the Qt coding style: https://wiki.qt.io/Qt_Coding_Style

#if !defined(QT_MAPNATIVE_STATIC)
#  if defined(QT_BUILD_MAPNATIVE_LIB)
#    define Q_MAPNATIVE_EXPORT Q_DECL_EXPORT
#  else
#    define Q_MAPNATIVE_EXPORT Q_DECL_IMPORT
#  endif
#else
#  define Q_MAPNATIVE_EXPORT
#endif

namespace QMapNativeTypes {

typedef QPair<double, double> Coordinate;
typedef QPair<Coordinate, double> CoordinateZoom;
typedef QPair<double, double> ProjectedMeters;

typedef QVector<Coordinate> Coordinates;
typedef QVector<Coordinates> CoordinatesCollection;

typedef QVector<CoordinatesCollection> CoordinatesCollections;

struct Q_MAPNATIVE_EXPORT Feature {
    enum Type {
        PointType = 1,
        LineStringType,
        PolygonType
    };

    /*! Class constructor. */
    Feature(Type type_ = PointType, const CoordinatesCollections& geometry_ = CoordinatesCollections(),
            const QVariantMap& properties_ = QVariantMap(), const QVariant& id_ = QVariant())
        : type(type_), geometry(geometry_), properties(properties_), id(id_) {}

    Type type;
    CoordinatesCollections geometry;
    QVariantMap properties;
    QVariant id;
};

struct Q_MAPNATIVE_EXPORT ShapeAnnotationGeometry {
    enum Type {
        LineStringType = 1,
        PolygonType,
        MultiLineStringType,
        MultiPolygonType
    };

    /*! Class constructor. */
    ShapeAnnotationGeometry(Type type_ = LineStringType, const CoordinatesCollections& geometry_ = CoordinatesCollections())
        : type(type_), geometry(geometry_) {}

    Type type;
    CoordinatesCollections geometry;
};

struct Q_MAPNATIVE_EXPORT SymbolAnnotation {
    Coordinate geometry;
    QString icon;
};

struct Q_MAPNATIVE_EXPORT LineAnnotation {
    /*! Class constructor. */
    LineAnnotation(const ShapeAnnotationGeometry& geometry_ = ShapeAnnotationGeometry(), float opacity_ = 1.0f,
            float width_ = 1.0f, const QColor& color_ = Qt::black)
        : geometry(geometry_), opacity(opacity_), width(width_), color(color_) {}

    ShapeAnnotationGeometry geometry;
    float opacity;
    float width;
    QColor color;
};

struct Q_MAPNATIVE_EXPORT FillAnnotation {
    /*! Class constructor. */
    FillAnnotation(const ShapeAnnotationGeometry& geometry_ = ShapeAnnotationGeometry(), float opacity_ = 1.0f,
            const QColor& color_ = Qt::black, const QVariant& outlineColor_ = QVariant())
        : geometry(geometry_), opacity(opacity_), color(color_), outlineColor(outlineColor_) {}

    ShapeAnnotationGeometry geometry;
    float opacity;
    QColor color;
    QVariant outlineColor;
};

typedef QVariant Annotation;
typedef quint32 AnnotationID;
typedef QVector<AnnotationID> AnnotationIDs;

enum NetworkMode {
    Online, // Default
    Offline,
};

Q_MAPNATIVE_EXPORT QVector<QPair<QString, QString> >& defaultStyles();

Q_MAPNATIVE_EXPORT NetworkMode networkMode();
Q_MAPNATIVE_EXPORT void setNetworkMode(NetworkMode);

// This struct is a 1:1 copy of mapnative::CustomLayerRenderParameters.
struct Q_MAPNATIVE_EXPORT CustomLayerRenderParameters {
    double width;
    double height;
    double latitude;
    double longitude;
    double zoom;
    double bearing;
    double pitch;
    double fieldOfView;
};

class Q_MAPNATIVE_EXPORT CustomLayerHostInterface {
public:
    virtual ~CustomLayerHostInterface() = default;
    virtual void initialize() = 0;
    virtual void render(const CustomLayerRenderParameters&) = 0;
    virtual void deinitialize() = 0;
};

Q_MAPNATIVE_EXPORT double metersPerPixelAtLatitude(double latitude, double zoom);
Q_MAPNATIVE_EXPORT ProjectedMeters projectedMetersForCoordinate(const Coordinate &);
Q_MAPNATIVE_EXPORT Coordinate coordinateForProjectedMeters(const ProjectedMeters &);

} // namespace QMapNativeTypes

Q_DECLARE_METATYPE(QMapNativeTypes::Coordinate);
Q_DECLARE_METATYPE(QMapNativeTypes::Coordinates);
Q_DECLARE_METATYPE(QMapNativeTypes::CoordinatesCollection);
Q_DECLARE_METATYPE(QMapNativeTypes::CoordinatesCollections);
Q_DECLARE_METATYPE(QMapNativeTypes::Feature);

Q_DECLARE_METATYPE(QMapNativeTypes::SymbolAnnotation);
Q_DECLARE_METATYPE(QMapNativeTypes::ShapeAnnotationGeometry);
Q_DECLARE_METATYPE(QMapNativeTypes::LineAnnotation);
Q_DECLARE_METATYPE(QMapNativeTypes::FillAnnotation);

#endif // QMAPNATIVETYPES_H
