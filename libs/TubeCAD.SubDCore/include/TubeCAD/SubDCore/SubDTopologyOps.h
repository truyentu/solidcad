// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDTopologyOps.h
// Layer 1 pure C++17 + Eigen3 Sub-D cage topology operators, crease/flatten & self-intersection checks.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>

#include <Eigen/Core>

#include <array>
#include <string>
#include <utility>
#include <vector>

namespace TubeCAD::SubDCore {

using EdgePair = std::pair<int, int>;

struct ExtrudeOptions {
    double distanceMm = 10.0;
    double scaleFactor = 1.0;
    int segments = 1;
    bool useExplicitDirection = false;
    Eigen::Vector3d direction = Eigen::Vector3d::UnitZ();
};

struct ReturnFlangeOptions {
    double flangeWidthMm = 20.0;
    double foldAngleDeg = 90.0;
    bool foldInward = true;
    double bendCreasePercent = 60.0; // maps [0..100] -> [0..10]
    int depthSpans = 1;
    bool draftSafeAlign = false;
    Eigen::Vector3d draftPullDir = Eigen::Vector3d::UnitZ();
    bool tagAsSubDFlange = true;
    bool antiFoldClamp = true;
};

struct InsertLoopOptions {
    double slideRatio = 0.5;
    bool snapMidpoint = true;        // snaps [0.47, 0.53] -> exact 0.50
    int segments = 1;
    double pinch = 0.0;
    bool preserveCurvature = true;
};

struct KnifePoint {
    int faceIdx = -1;
    int edgeV0 = -1;
    int edgeV1 = -1;
    double edgeT = 0.5;
    Eigen::Vector3d position = Eigen::Vector3d::Zero();
};

struct BridgeOptions {
    int segments = 2;
    double tension = 0.0;
    int twistOffset = 0;
    bool flipDirection = false;
    bool autoUntwist = true;
};

enum class MergeMode : uint8_t {
    Center = 0,
    First = 1,
    Last = 2
};

struct CageSelectionSet {
    std::vector<int> vertices;
    std::vector<EdgePair> edges;
    std::vector<int> faces;
};

struct AutoFadeDartOptions {
    double minTipSharpness = 5.0;
    double step1Sharpness = 3.0;
    double tipSharpness = 1.0;
    double singleEdgeSharpness = 3.0;
    bool fadePreserveBoundaryEnds = true;
};

enum class FlattenPlaneMode : uint8_t {
    BestFit = 0,
    WorldX = 1,
    WorldY = 2,
    WorldZ = 3,
    ExplicitPlane = 4
};

struct FlattenOptions {
    FlattenPlaneMode mode = FlattenPlaneMode::BestFit;
    Eigen::Vector3d planeOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d planeNormal = Eigen::Vector3d::UnitZ();
    bool tagAsSubDFlatPad = true;
    bool includeOneRingForLimitFlatness = true;
};

struct TopoOpResult {
    bool ok = false;
    std::string diagnosticCode;
    std::string errorMessage;
    std::vector<int> createdVertices;
    std::vector<int> createdFaces;
    std::vector<EdgePair> createdEdges;
    int clampedCornerCount = 0;
    int fadedDartTipCount = 0;
    double snappedRatio = 0.5;
};

struct FlattenResult {
    bool ok = false;
    Eigen::Vector3d planeOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d planeNormal = Eigen::Vector3d::UnitZ();
    double maxSignedDistBeforeMm = 0.0;
    double maxSignedDistAfterMm = 0.0;
    std::string errorMessage;
};

struct SelfIntersectionCheckResult {
    bool ok = true; // true = clean (0 folds, 0 self-intersections)
    bool hasOneRingFold = false;
    bool hasNonLocalSelfIntersect = false;
    std::string diagnosticCode; // "ERR_SUBD_SELF_INTERSECT" when !ok
    std::string errorMessage;
    std::vector<int> invalidFaceIndices;
    double checkTimeMs = 0.0;
};

class SubDTopologyOps {
public:
    // --- Extrude, Return Flange & Loop/Knife/Chamfer (SubDTopoExtrudeAndLoop.cpp) ---
    static TopoOpResult extrudeFaces(SubDCage& cage, const std::vector<int>& faceIndices,
                                     const ExtrudeOptions& opts = {});
    static TopoOpResult extrudeEdges(SubDCage& cage, const std::vector<EdgePair>& boundaryEdges,
                                     const ExtrudeOptions& opts = {});
    static TopoOpResult buildReturnFlange(SubDCage& cage, const std::vector<EdgePair>& boundaryEdges,
                                          const ReturnFlangeOptions& opts = {});
    static TopoOpResult insertEdgeLoop(SubDCage& cage, int v0, int v1,
                                       const InsertLoopOptions& opts = {});
    static TopoOpResult offsetEdgeLoop(SubDCage& cage, const std::vector<EdgePair>& loopEdges,
                                       double offsetDistMm);
    static TopoOpResult knifeSplit(SubDCage& cage, const std::vector<KnifePoint>& points);
    static TopoOpResult chamferEdges(SubDCage& cage, const std::vector<EdgePair>& edges,
                                     double widthMm, int segments = 1);

    // --- Bridge, Fill, Merge/Sew, Delete/Dissolve, Subdivide, Flip, QuadDraw, Wrap (SubDTopoBridgeFillDissolve.cpp) ---
    static TopoOpResult bridgeEdgeLoops(SubDCage& cage, const std::vector<EdgePair>& loopA,
                                        const std::vector<EdgePair>& loopB,
                                        const BridgeOptions& opts = {});
    static TopoOpResult quadFillHole(SubDCage& cage, const std::vector<int>& orderedBoundaryLoop,
                                     int rotationOffset = 0);
    static TopoOpResult smartFill(SubDCage& cage, const std::vector<int>& orderedBoundaryLoop);
    static TopoOpResult mergeVertices(SubDCage& cage, const std::vector<int>& vertexIndices,
                                      MergeMode mode = MergeMode::Center);
    static TopoOpResult sewBoundaryEdges(SubDCage& cage, const std::vector<EdgePair>& edgesA,
                                         const std::vector<EdgePair>& edgesB, double sewTolMm = 2.0);
    static TopoOpResult deleteSelection(SubDCage& cage, const CageSelectionSet& sel);
    static TopoOpResult dissolveSelection(SubDCage& cage, const CageSelectionSet& sel);
    static TopoOpResult subdivideSelection(SubDCage& cage, const std::vector<int>& faceIndices);
    static TopoOpResult flipNormals(SubDCage& cage, const std::vector<int>& faceIndices = {});
    static TopoOpResult quadDrawAddQuad(SubDCage& cage, const std::array<Eigen::Vector3d, 4>& pts,
                                        const Eigen::Vector3d& hintNormal,
                                        double weldTolMm = 1.5, int zoneTag = 0);
    static SubDCage wrapAroundCylinder(const std::vector<Eigen::Vector3d>& spinePoints,
                                       double radiusMm, int radialSegs = 8, int lengthSegs = 6,
                                       double offsetMm = 0.0);

    // --- Crease, Auto-Fade Dart Tips, Flatten, Relax & Self-Intersection Checks (SubDTopoCreaseFlattenCheck.cpp) ---
    static TopoOpResult paintCrease(SubDCage& cage, const std::vector<EdgePair>& edges,
                                    double creasePercent, bool autoFadeDartTips = false);
    static TopoOpResult autoFadeDartTips(SubDCage& cage, const AutoFadeDartOptions& opts = {});
    static FlattenResult flattenToPlane(SubDCage& cage, const std::vector<int>& faceIndices,
                                        const FlattenOptions& opts = {});
    static TopoOpResult paintRelax(SubDCage& cage, const std::vector<int>& vertexIndices,
                                   double strength = 0.35, int iterations = 2,
                                   bool lockBoundary = true);
    static SelfIntersectionCheckResult checkOneRingFold(
        const SubDCage& cage,
        const std::vector<Eigen::Vector3d>& prevVertices,
        const std::vector<int>& movedVertices = {});
    static SelfIntersectionCheckResult checkSelfIntersection(
        const SubDCage& cage,
        const std::vector<Eigen::Vector3d>* prevVertices = nullptr);
};

} // namespace TubeCAD::SubDCore
