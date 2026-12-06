// libs/TubeCAD.Model/include/TubeCAD/Model/Core/TopoRef.h
#pragma once

#include <TubeCAD/Geometry/Math/Vector3.h>

#include <QString>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <array>

namespace TubeCAD::Model {

class FeatureShapeHistory;

enum class TopoRole {
    TopCap,
    BottomCap,
    SideWall,
    FilletFace,
    ChamferFace,
    RevolveFace,
    StlTrimmedCap,
    OffsetFace,
    ShellInnerWall,
    HoleCylindricalWall,
    SplitCap,
    TubeOuterWall,
    TubeInnerWall,
    TubeStartCap,
    TubeEndCap,
    TubeNotchCut,
    TubeBendOuter,
    TubeBendInner,
    GenericFace,
    GenericEdge,
    SubDOuterSkin,
    SubDInnerSkin,
    SubDRim,
    SubDFlatPad,
    SubDFlange,
    SubDPanelSeamWall
};

enum class TopoRefState {
    Valid,
    StaleMissingRef,
    Ambiguous
};

enum class DihedralConvexity {
    Unknown = 0,
    Convex,
    Concave,
    Smooth
};

enum class TopoGeomKind {
    Unknown = 0,
    Plane,
    Cylinder,
    Cone,
    Sphere,
    Torus,
    BSplineSurface,
    OtherSurface,
    Line,
    Circle,
    Ellipse,
    BSplineCurve,
    OtherCurve
};

struct SemanticFaceKey {
    int creatorFeatureId = -1;
    TopoRole role = TopoRole::GenericFace;
    int profileIndex = -1;
    int sketchEntityId = -1;
    int instanceIndex = -1;

    bool isMeaningful() const noexcept {
        return creatorFeatureId >= 0 &&
               (role != TopoRole::GenericFace || sketchEntityId >= 0 || profileIndex >= 0 || instanceIndex >= 0);
    }

    bool operator==(const SemanticFaceKey& o) const noexcept {
        return creatorFeatureId == o.creatorFeatureId &&
               role == o.role &&
               profileIndex == o.profileIndex &&
               sketchEntityId == o.sketchEntityId &&
               instanceIndex == o.instanceIndex;
    }

    bool operator!=(const SemanticFaceKey& o) const noexcept { return !(*this == o); }

    bool operator<(const SemanticFaceKey& o) const noexcept {
        if (creatorFeatureId != o.creatorFeatureId) return creatorFeatureId < o.creatorFeatureId;
        if (role != o.role) return static_cast<int>(role) < static_cast<int>(o.role);
        if (instanceIndex != o.instanceIndex) return instanceIndex < o.instanceIndex;
        if (profileIndex != o.profileIndex) return profileIndex < o.profileIndex;
        return sketchEntityId < o.sketchEntityId;
    }
};

struct TopoRef {
    int bodyId = 0;
    int creatorFeatureId = -1;
    TopoRole role = TopoRole::GenericFace;
    int sketchEntityId = -1;
    std::array<double, 3> centroid = {0.0, 0.0, 0.0};
    std::array<double, 3> normal = {0.0, 0.0, 1.0};
    double areaOrLength = 0.0;

    // TopoRef v2 (Tier 2 Semantic Provenance + Tier 3 BRepNet Invariant Signature)
    int schemaVer = 2;
    int profileIndex = -1;
    int instanceIndex = -1;
    int localEdgeIndex = 0;
    SemanticFaceKey adjFaceA{};
    SemanticFaceKey adjFaceB{};
    TopoGeomKind geomKind = TopoGeomKind::Unknown;
    DihedralConvexity convexity = DihedralConvexity::Unknown;
    bool isClosedLoop = false;
    double curveRadius = 0.0;
    std::array<double, 3> bboxNormalizedCentroid = {0.5, 0.5, 0.5};
    bool hasBboxNormalized = false;

    bool isValidRef() const noexcept { return creatorFeatureId >= 0; }

    SemanticFaceKey semanticFaceKey() const noexcept {
        return {creatorFeatureId, role, profileIndex, sketchEntityId, instanceIndex};
    }
};

struct TopoResolveResult {
    TopoRefState state = TopoRefState::StaleMissingRef;
    TopoDS_Shape shape;
    QString diagnostic;

    bool isValid() const noexcept {
        return state == TopoRefState::Valid && !shape.IsNull();
    }
};

/**
 * @brief 3-tier topological reference capture and resolution engine (Stage 2A / TopoRef v2).
 */
class TopoRefResolver {
public:
    static TopoRef capturePrismCapRef(
        int bodyId,
        int featureId,
        TopoRole capRole,
        const TopoDS_Shape& shape,
        const Geometry::Vector3& extrudeDir,
        const FeatureShapeHistory* history = nullptr);

    static TopoRef captureFaceRef(
        int bodyId,
        int featureId,
        TopoRole role,
        int sketchEntityId,
        const TopoDS_Face& face,
        const TopoDS_Shape& ownerShape = TopoDS_Shape(),
        const FeatureShapeHistory* history = nullptr);

    static TopoResolveResult resolveFace(
        const TopoRef& ref,
        const TopoDS_Shape& currentShape,
        int currentFeatureId = -1,
        const FeatureShapeHistory* history = nullptr);

    static bool computeNormalizedBBoxCoords(
        const TopoDS_Shape& ownerShape,
        const std::array<double, 3>& worldPt,
        std::array<double, 3>& outNorm);
};

} // namespace TubeCAD::Model
