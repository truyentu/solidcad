// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchChainOffsetOps.h
// Layer 2 SOLIDWORKS x Onshape 2D Offset Entities: Single / Open Chain / Closed Loop, Bi-directional & Cap Ends.
#pragma once

#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include <TubeCAD/Model/Sketch/SketchFabOps.h>

#include <Eigen/Core>
#include <QString>
#include <vector>

namespace TubeCAD::Model {

class Sketch;

enum class OffsetCapEnds {
    None = 0,
    Arcs = 1,
    Lines = 2
};

struct OffsetChainOptions {
    double distanceMm = 5.0;
    bool selectChain = true;
    bool reverseDirection = false;
    bool bidirectional = false;
    OffsetCapEnds capEnds = OffsetCapEnds::None;
    bool makeBaseConstruction = false;
};

struct OffsetChainElement {
    int entityId = -1;
    ProfileEdgeKind kind = ProfileEdgeKind::Line;
    Eigen::Vector2d start{0.0, 0.0};
    Eigen::Vector2d end{0.0, 0.0};
    Eigen::Vector2d center{0.0, 0.0};
    double radius = 0.0;
    double startAngle = 0.0;
    double endAngle = 0.0;
    bool ccw = true;
};

struct CollectedChain2D {
    std::vector<OffsetChainElement> elements;
    bool isClosedLoop = false;
    bool isValid() const noexcept { return !elements.empty(); }
};

struct OffsetPreviewResult {
    bool success = false;
    QString errorCode;
    bool isClosedLoop = false;
    std::vector<int> sourceEntityIds;
    std::vector<ProfileEdge2D> primaryEdges;
    std::vector<ProfileEdge2D> secondaryEdges;
    std::vector<ProfileEdge2D> capEdges;
    Eigen::Vector2d arrowOrigin{0.0, 0.0};
    Eigen::Vector2d arrowDirection{0.0, 1.0};
    double effectiveSignedOffsetMm = 0.0;
};

class SketchChainOffsetOps {
public:
    // Walk connected Line/Arc/Circle chain from seed entity (normalizing closed loops to CCW)
    static CollectedChain2D collectConnectedChain(
        const Sketch& sketch,
        int seedEntityId,
        bool selectChain = true,
        double weldTolMm = 0.05);

    // Compute live preview curves (primary, optional secondary, optional end caps) without mutating Sketch
    static OffsetPreviewResult computeOffsetPreview(
        const Sketch& sketch,
        int seedEntityId,
        const OffsetChainOptions& opts);

    // Commit offset preview to Sketch (welding shared vertices cleanly & honoring Make Base Construction)
    static SketchOpResult commitOffsetChain(
        Sketch& sketch,
        int seedEntityId,
        const OffsetChainOptions& opts);
};

} // namespace TubeCAD::Model
