// src/app/DatumBRepPickController.h
// Unified depth-sorted raycast across B-Rep Solids (PartDocument), TubeFrameAssembly,
// Datum Points/Axes/Planes, and STL BVH for Reference Plane / Axis / Point tools (B2-03).
#pragma once

#include <TubeCAD/Model/Features/ReferenceDatumSolver.h>

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <functional>
#include <utility>
#include <vector>

class DatumManager;
class DatumPointOverlay;
class ReferencePlaneVisualizer;
class VTKViewerWidget;

namespace TubeCAD::App {
class InteractionCoordinator;
struct ScanSessionState;
}

namespace TubeCAD::Scan {
struct RayHit;
}

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::UI {
class FloatingCommandCard;
}

namespace TubeCAD::AppShell {

struct UnifiedDatumPickResult {
    bool hit = false;
    double rayT = 1e30;
    TubeCAD::Model::DatumRefInput ref{};
    QString statusMessage;
};

class DatumBRepPickController {
public:
    using TubeShapesProvider = std::function<std::vector<std::pair<int, TopoDS_Shape>>()>;

    static UnifiedDatumPickResult raycastForDatumTool(
        const QString& activeCommandId,
        int toolModeIndex,
        const Eigen::Vector3d& rayOrigin,
        const Eigen::Vector3d& rayDir,
        const TubeCAD::Model::PartDocument* partDoc,
        const TubeShapesProvider& tubeShapesProvider,
        const DatumPointOverlay* ptOverlay,
        const DatumManager* datumMgr,
        VTKViewerWidget* vtkWidget,
        ReferencePlaneVisualizer* planeVis,
        double stlClosestT = 1e30);

    static bool dispatchPickToActiveTool(
        TubeCAD::App::InteractionCoordinator* coord,
        TubeCAD::UI::FloatingCommandCard* card,
        const UnifiedDatumPickResult& pick);

    static void syncConstructPlaneChips(
        TubeCAD::App::InteractionCoordinator* coord,
        TubeCAD::UI::FloatingCommandCard* card);

    static bool raycastStlWorldRay(
        const TubeCAD::App::ScanSessionState& state,
        VTKViewerWidget* vtkWidget,
        const Eigen::Vector3d& rayOrigin,
        const Eigen::Vector3d& rayDir,
        TubeCAD::Scan::RayHit& outHit,
        Eigen::Vector3d& outCamRaw,
        Eigen::Vector3d& outRawDir,
        double& outWorldT);
};

} // namespace TubeCAD::AppShell
