// libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/ISubDToBRepBridge.h
// Layer 2 headless OCCT 7.9.0 bridge interface from SubDCage to NURBS B-Rep Solid/Shell.
#pragma once

#include <TubeCAD/SubDCore/ISubDEvaluator.h>
#include <TubeCAD/SubDCore/SubDCage.h>

#include <TopoDS_Shape.hxx>

#include <string>
#include <vector>

namespace TubeCAD::SurfaceBRep {

enum class FacePackingMode : uint8_t {
    Normal = 0,     // Direct C2 rectangular M x N regular patch packing
    OneToOne = 1    // 1 patch = 1 untrimmed cubic NURBS face
};

struct FaceProvenanceEntry {
    int faceIndex = -1; // 1-based index in TopTools_IndexedMapOfShape(shape, TopAbs_FACE)
    int packedGroup = 0;
    int skinLayer = 0;
    int userRegionId = 0;
    int primaryBaseFaceId = -1;
    std::vector<int> baseFaceIds;
};

using FaceProvenanceMap = std::vector<FaceProvenanceEntry>;

struct BRepConversionOptions {
    FacePackingMode packingMode = FacePackingMode::Normal;
    int maxIsolationLevel = 2;
    bool useInfSharpPatch = true;
    SubDCore::BoundaryInterpolation boundaryMode = SubDCore::BoundaryInterpolation::EdgeAndCorner;
    double sewingToleranceMm = 1e-3;
    bool makeSolidIfClosed = true;
    bool enableBfrG1Refinement = true; // Production default: local Bfr::Surface<double> clamped cubic fit for EV patches
    double targetEvG1Deg = 0.5;
};

struct BRepConversionResult {
    bool ok = false;
    TopoDS_Shape shape;
    bool isSolid = false;
    bool isBRepValid = false;
    int rawPatchCount = 0;
    int regularPatchCount = 0;
    int irregularPatchCount = 0;
    int packedBlockCount = 0;
    int faceCount = 0;
    int freeEdgeCount = 0;
    int transitionSplitCount = 0;
    double volumeMm3 = 0.0;
    double convertTimeMs = 0.0;
    FaceProvenanceMap faceProvenance;
    std::vector<int> invalidFaceIndices;
    std::string diagnosticCode; // "ERR_BREP_CONVERT_INVALID" when Sewing/BRepCheck fails
    std::string errorMessage;
};

class ISubDToBRepBridge {
public:
    virtual ~ISubDToBRepBridge() = default;

    virtual BRepConversionResult convert(const SubDCore::SubDCage& cage,
                                         const BRepConversionOptions& opts = {}) const = 0;
};

} // namespace TubeCAD::SurfaceBRep
