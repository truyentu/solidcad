// libs/TubeCAD.Model/include/TubeCAD/Model/Analysis/UniversalMeasureEngine.h
// Layer 2 pure OCCT 7.9.0 + Eigen3 + QtCore universal 3D measurement engine (0% VTK / QtWidgets / QtGui).
#pragma once

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Vertex.hxx>

namespace TubeCAD::Model {

enum class MeasureEntityKind {
    None = 0,
    Vertex,
    LinearEdge,
    CircularEdge,
    CurveEdge,
    PlanarFace,
    CylindricalFace,
    ConicalFace,
    SphericalFace,
    SolidBody,
    TubeMember,
    StlPoint,
    DatumPlane,
    DatumAxis,
    DatumPoint
};

enum class MeasureDistanceMode {
    MinClearance = 0,
    CenterToCenter = 1,
    MaxExtent = 2
};

struct MeasureEntity {
    MeasureEntityKind kind = MeasureEntityKind::None;
    QString domainTag; // "B-Rep", "Tube", "STL", "Datum"
    QString label;
    TopoDS_Shape shape;
    Eigen::Vector3d anchorPointWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d axisOriginWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d axisOrNormalWorld = Eigen::Vector3d::UnitZ();
    double radiusMm = 0.0;
    double lengthMm = 0.0;
    double areaMm2 = 0.0;
    double perimeterMm = 0.0;
    bool hasAxisOrNormal = false;
    bool hasCenter = false;
    bool isInternalHole = false;
    int sourceId = -1;

    bool isValid() const noexcept { return kind != MeasureEntityKind::None; }
};

struct MeasureResult {
    bool valid = false;
    bool isPair = false;
    MeasureDistanceMode distanceMode = MeasureDistanceMode::MinClearance;

    QString entity1Label;
    QString entity2Label;

    // Single-entity geometric metrics
    double lengthMm = 0.0;
    double diameterMm = 0.0;
    double radiusMm = 0.0;
    double areaMm2 = 0.0;
    double perimeterMm = 0.0;
    bool hasLength = false;
    bool hasDiameter = false;
    bool hasArea = false;

    // Pairwise geometric metrics
    double minDistanceMm = 0.0;
    double centerToCenterMm = 0.0;
    double maxExtentMm = 0.0;
    double parallelPlaneDistMm = 0.0;
    double displayedDistanceMm = 0.0;
    double angleDeg = 0.0;
    double supplementaryAngleDeg = 0.0;
    bool hasCenterToCenter = false;
    bool hasParallelPlaneDist = false;
    bool hasAngle = false;

    // Witness geometry in World mm
    Eigen::Vector3d point1World = Eigen::Vector3d::Zero();
    Eigen::Vector3d point2World = Eigen::Vector3d::Zero();
    Eigen::Vector3d deltaMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d normalOrAxisWorld = Eigen::Vector3d::UnitZ();

    QString formatStatusBarSummary() const;
    QString formatCardSummary() const;
    QString formatViewportLabel(bool includeDelta = true) const;
    QString formatClipboardReport() const;
};

class UniversalMeasureEngine {
public:
    static MeasureEntity fromVertex(const TopoDS_Vertex& vertex,
                                    const QString& domainTag,
                                    const QString& label = QString(),
                                    int sourceId = -1);

    static MeasureEntity fromEdge(const TopoDS_Edge& edge,
                                  const QString& domainTag,
                                  const QString& label = QString(),
                                  int sourceId = -1);

    static MeasureEntity fromFace(const TopoDS_Face& face,
                                  const QString& domainTag,
                                  const QString& label = QString(),
                                  const Eigen::Vector3d& pickPointWorld = Eigen::Vector3d::Zero(),
                                  int sourceId = -1);

    static MeasureEntity fromPoint(const Eigen::Vector3d& pointWorld,
                                   MeasureEntityKind kind,
                                   const QString& domainTag,
                                   const QString& label = QString(),
                                   const Eigen::Vector3d& normalOrAxis = Eigen::Vector3d::UnitZ(),
                                   bool hasNormalOrAxis = false,
                                   int sourceId = -1);

    static MeasureResult measureSingle(const MeasureEntity& entity);

    static MeasureResult measurePair(const MeasureEntity& first,
                                     const MeasureEntity& second,
                                     MeasureDistanceMode mode = MeasureDistanceMode::MinClearance);
};

} // namespace TubeCAD::Model
