/**
 * @file Instant3DManipulatorOps.h
 * @brief Multi-directional & multi-feature SOLIDWORKS Instant3D manipulator resolution (including 3D Sharp-Edge Fillet/Chamfer)
 */

#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/TopoRef.h>

#include <Eigen/Core>
#include <QPoint>
#include <QPointF>
#include <QString>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <functional>
#include <optional>

class QUndoStack;

namespace TubeCAD::Model {
class FeatureShapeHistory;
class PartDocument;
}

namespace TubeCAD::AppShell {

enum class Instant3DTargetKind {
    None,
    ExtrudeDepth1,       // Extrude / CutExtrude primary depth (supports flip-through-zero!)
    ExtrudeDepth2,       // Extrude TwoSides second depth
    ExtrudeSymmetric,    // Extrude Symmetric total depth (draggable from either end)
    OffsetFaceNormal,    // Existing OffsetFaceFeature along true face outward normal
    SideFacePushPull,    // Clicked planar face on any 3D solid -> parametric OffsetFaceFeature push/pull
    SketchToExtrude,     // Unconsumed closed 2D Sketch -> live Boss or Cut Extrude
    FilletRadius,        // Existing FilletFeature radius (mm)
    ChamferDistance,     // Existing ChamferFeature primary distance D1 (mm)
    ChamferDistance2,    // Existing ChamferFeature secondary distance D2 (mm)
    SharpEdgeFillet,     // Clicked sharp 3D edge -> parametric FilletFeature (R)
    SharpEdgeChamferSym, // Clicked sharp 3D edge -> symmetric ChamferFeature (D x 45 deg)
    SharpEdgeChamferD1,  // Clicked sharp 3D edge -> asymmetric ChamferFeature setback D1
    SharpEdgeChamferD2,  // Clicked sharp 3D edge -> asymmetric ChamferFeature setback D2
    RevolveAngle         // RevolveFeature / CutRevolveFeature angle (deg)
};

enum class EdgeInstantMode {
    Fillet = 0,
    ChamferSym = 1,
    ChamferAsym = 2
};

struct SelectedSolidFaceContext {
    int featureId = -1;
    int bodyId = -1;
    int faceIndex = -1; // 0-based TopExp_Explorer(shape, TopAbs_FACE)
    bool isPlanar = false;
    Eigen::Vector3d centroidWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d outwardNormalWorld = Eigen::Vector3d::UnitZ();
    QString label;
    TubeCAD::Model::TopoRef faceRef{};
};

struct SelectedSolidEdgeContext {
    int featureId = -1;
    int bodyId = -1;
    TubeCAD::Model::TopoRef edgeRef;
    EdgeInstantMode mode = EdgeInstantMode::Fillet;
    Eigen::Vector3d midpointWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d bisectorDirWorld = Eigen::Vector3d(1.0, 1.0, 1.0).normalized();
    Eigen::Vector3d setbackDir1World = Eigen::Vector3d::UnitX();
    Eigen::Vector3d setbackDir2World = Eigen::Vector3d::UnitY();
    QString label;
};

struct Instant3DHandleSpec {
    Instant3DTargetKind kind = Instant3DTargetKind::None;
    int featureId = -1;
    int sketchId = -1;
    int faceIndex = -1;
    Eigen::Vector3d baseWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d dirWorld = Eigen::Vector3d::UnitZ();
    double currentValue = 0.0;   // Signed or positive depending on kind
    double displaySpanMm = 24.0; // Visual 3D arrow shaft length
    bool startFlipped = false;   // Initial flip flag for ExtrudeDepth1
    QString label;
    QString unitSuffix = QStringLiteral("mm");
    std::optional<TubeCAD::Model::TopoRef> edgeRef = std::nullopt;
    std::optional<TubeCAD::Model::TopoRef> faceRef = std::nullopt;
};

struct Instant3DResolvedHandles {
    Instant3DHandleSpec primary;
    Instant3DHandleSpec secondary;

    bool hasPrimary() const noexcept { return primary.kind != Instant3DTargetKind::None; }
    bool hasSecondary() const noexcept { return secondary.kind != Instant3DTargetKind::None; }
};

struct ProjectedHandleAxis2D {
    bool valid = false;
    QPoint basePx{0, 0};
    QPoint tipPx{0, 0};
    QPointF unitScreenDir{0.0, -1.0};
    double pixelsPerMm = 2.0;
};

class Instant3DManipulatorOps {
public:
    using RefreshCallback = std::function<void()>;
    using WorldToScreenFunc = std::function<bool(const Eigen::Vector3d&, QPointF&)>;

    static ProjectedHandleAxis2D projectHandleAxisToScreen(
        const Instant3DHandleSpec& spec,
        const Eigen::Vector3d& cameraPosWorld,
        const WorldToScreenFunc& worldToScreenF);

    static TopoDS_Face faceAtIndex(const TopoDS_Shape& shape, int faceIndex);

    static bool computeFaceCentroidAndNormal(
        const TopoDS_Shape& shape,
        int faceIndex,
        Eigen::Vector3d& outCentroid,
        Eigen::Vector3d& outOutwardNormal,
        bool& outIsPlanar);

    static bool extractPlanarSketchFrameFromFace(
        const TopoDS_Shape& shape,
        int faceIndex,
        TubeCAD::Geometry::Plane& outPlane);

    static bool buildSharpEdgeContext(
        const TopoDS_Shape& shape,
        int featureId,
        int bodyId,
        const TopoDS_Edge& edge,
        SelectedSolidEdgeContext& outCtx,
        const TubeCAD::Model::FeatureShapeHistory* shapeHistory = nullptr);

    static Instant3DResolvedHandles resolveIdleHandles(
        TubeCAD::Model::PartDocument* doc,
        int selectedFeatureId,
        int selectedSketchId,
        const std::optional<SelectedSolidFaceContext>& selectedFace,
        const std::optional<SelectedSolidEdgeContext>& selectedEdge = std::nullopt);

    static double snapDraggedValue(
        const Instant3DHandleSpec& startSpec,
        double rawDeltaUnits,
        bool fineShift);

    static TopoDS_Shape buildTransientDragPreview(
        TubeCAD::Model::PartDocument* doc,
        const Instant3DHandleSpec& startSpec,
        double snappedValue,
        bool& outIsCut);

    static bool applyLiveInPlaceDrag(
        TubeCAD::Model::PartDocument* doc,
        const Instant3DHandleSpec& startSpec,
        double snappedValue,
        RefreshCallback onViewsChanged = {});

    static void restoreCancelledInPlaceDrag(
        TubeCAD::Model::PartDocument* doc,
        const Instant3DHandleSpec& startSpec,
        RefreshCallback onViewsChanged = {});

    static int commitDragWithUndo(
        TubeCAD::Model::PartDocument* doc,
        QUndoStack* undoStack,
        const Instant3DHandleSpec& startSpec,
        double finalSnappedValue,
        RefreshCallback onViewsChanged = {});
};

} // namespace TubeCAD::AppShell
