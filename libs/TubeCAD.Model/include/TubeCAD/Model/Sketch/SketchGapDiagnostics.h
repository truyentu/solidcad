// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchGapDiagnostics.h
// Pure Layer 2 Open Contour / Micro-Gap Diagnostics & 1-Click Close Gaps (0% VTK / QtWidgets).
#pragma once

#include <Eigen/Core>
#include <vector>

namespace TubeCAD::Model {

class Sketch;

struct OpenEndpointInfo {
    int pointId = -1;
    int curveEntityId = -1;
    Eigen::Vector2d pos{0.0, 0.0};
};

struct MicroGapPair {
    int pointAId = -1;
    int pointBId = -1;
    int curveAId = -1;
    int curveBId = -1;
    Eigen::Vector2d posA{0.0, 0.0};
    Eigen::Vector2d posB{0.0, 0.0};
    Eigen::Vector2d midpoint{0.0, 0.0};
    double gapMm = 0.0;
};

struct GapDiagnosticReport {
    std::vector<OpenEndpointInfo> openEndpoints;
    std::vector<MicroGapPair> microGaps;
    std::vector<int> microSegmentIds;
    std::vector<int> duplicateEntityIds;
    int nonConstructionCurveCount = 0;
    int closedProfileCount = 0;

    bool hasIssues() const noexcept
    {
        return !openEndpoints.empty() || !microGaps.empty() ||
               !microSegmentIds.empty() || !duplicateEntityIds.empty();
    }
    bool canAutoRepair() const noexcept
    {
        return !microGaps.empty() || !microSegmentIds.empty() || !duplicateEntityIds.empty();
    }
};

struct CloseGapsResult {
    bool success = false;
    int closedGapCount = 0;
    int removedMicroSegments = 0;
    int removedDuplicates = 0;
    int closedProfilesAfter = 0;
    bool solverOk = true;
};

class SketchGapDiagnostics {
public:
    static GapDiagnosticReport diagnoseOpenContours(
        const Sketch& sketch,
        double maxGapMm = 2.0,
        double microSegTolMm = 0.05,
        double dupTolMm = 0.02);

    static CloseGapsResult closeAllGaps(
        Sketch& sketch,
        double maxGapMm = 2.0,
        double microSegTolMm = 0.05,
        double dupTolMm = 0.02);

    static bool isPointFixed(const Sketch& sketch, int pointId);
};

} // namespace TubeCAD::Model
