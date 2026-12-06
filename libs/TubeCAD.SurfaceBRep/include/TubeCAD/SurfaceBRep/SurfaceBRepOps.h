// libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/SurfaceBRepOps.h
// Layer 2 headless OCCT quality metrics, Boolean Cut, Fillet, and STEP round-trip utilities.
#pragma once

#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/SubDCage.h>

#include <Eigen/Core>
#include <TopoDS_Shape.hxx>

#include <string>
#include <vector>

namespace TubeCAD::SurfaceBRep {

struct SurfaceDeviationStats {
    bool ok = false;
    int sampleCount = 0;
    double maxDeviationMm = 0.0;
    double rmsDeviationMm = 0.0;
    double meanDeviationMm = 0.0;
    std::string worstDevDiag;
    std::string errorMessage;
};

struct ContinuityAngleStats {
    bool ok = false;
    int sharedEdgeCount = 0;
    int smoothEdgeCount = 0;
    int sharpCreaseEdgeCount = 0;
    int evSmoothEdgeCount = 0;
    double maxSmoothG1AngleDeg = 0.0;
    double meanSmoothG1AngleDeg = 0.0;
    double maxEvG1AngleDeg = 0.0;
    double meanEvG1AngleDeg = 0.0;
    std::string worstSmoothEdgeDiag;
    std::string errorMessage;
};

struct CylinderHoleSpec {
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d axisDir = Eigen::Vector3d::UnitZ();
    double diameterMm = 8.5;
    double halfLengthMm = 100.0;
};

struct BooleanCutResult {
    bool ok = false;
    TopoDS_Shape resultShape;
    bool isBRepValid = false;
    double volumeBeforeMm3 = 0.0;
    double volumeAfterMm3 = 0.0;
    double actualRemovedVolumeMm3 = 0.0;
    std::string errorMessage;
};

struct CreaseFilletResult {
    bool ok = false;
    TopoDS_Shape resultShape;
    bool isBRepValid = false;
    int candidateSharpEdgeCount = 0;
    int filletedEdgeCount = 0;
    int failedEdgeCount = 0;
    std::vector<std::string> edgeFailureLogs;
    std::string errorMessage;
};

struct StepRoundTripResult {
    bool ok = false;
    TopoDS_Shape reimportedShape;
    bool exportedBRepValid = false;
    bool reimportedBRepValid = false;
    double volumeBeforeMm3 = 0.0;
    double volumeAfterMm3 = 0.0;
    double relativeVolumeError = 0.0;
    size_t fileSizeBytes = 0;
    std::string errorMessage;
};

class SurfaceBRepOps {
public:
    static double computeVolumeMm3(const TopoDS_Shape& shape);
    static int countFaces(const TopoDS_Shape& shape);
    static int countFreeEdges(const TopoDS_Shape& shape);

    static SurfaceDeviationStats measureDeviationVsLimit(
        const TopoDS_Shape& brepShape,
        const SubDCore::OpenSubdivEvaluator& evaluator,
        int samplesPerFaceAxis = 3);

    static ContinuityAngleStats measureEdgeContinuityG1(
        const TopoDS_Shape& brepShape,
        const SubDCore::SubDCage& cage,
        const SubDCore::OpenSubdivEvaluator& evaluator,
        double sharpCreaseAngleDeg = 20.0);

    static BooleanCutResult cutThroughCylindricalHoles(
        const TopoDS_Shape& solidShape,
        const std::vector<CylinderHoleSpec>& holes,
        double fuzzyTolMm = 1e-3);

    static CreaseFilletResult filletSharpCreaseEdges(
        const TopoDS_Shape& solidShape,
        double filletRadiusMm,
        double minDihedralAngleDeg = 25.0,
        bool onlyLargestRimLoop = false);

    static StepRoundTripResult exportAndVerifyStepRoundTrip(
        const TopoDS_Shape& shape,
        const std::string& stepFilePath);
};

} // namespace TubeCAD::SurfaceBRep
