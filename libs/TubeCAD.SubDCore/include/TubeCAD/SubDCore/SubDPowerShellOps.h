// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDPowerShellOps.h
// Layer 1 pure C++17 + Eigen3 Power Shell 5.0 (SF-31):
// Variable wall thickness by region/face + Laplacian slope transition (<= 0.5 mm/edge)
// + Multi-Face Piercing (openFaceIndices) + Auto-Relief pass (OuterSkin drift <= 0.02 mm).
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>

#include <string>
#include <unordered_map>
#include <vector>

namespace TubeCAD::SubDCore {

struct PowerShellOptions {
    ThickenOptions baseOptions;
    std::unordered_map<int, double> regionThicknessMm; // Key: SubDCage::unpackUserRegion(faceBoundaryGroup)
    std::unordered_map<int, double> faceThicknessMm;   // Optional per-face override (takes priority over region)
    std::vector<int> openFaceIndices;                  // Faces removed to pierce openings (watertight rim generated)
    double maxTransitionSlopeMmPerEdge = 0.50;         // Max |t[u] - t[v]| across any cage edge after smoothing
    bool enableLocalPinchRelief = true;                // Up to maxPinchReliefPasses internal normal/tangent relief
    int maxPinchReliefPasses = 6;
};

struct PowerShellResult {
    ThickenResult thicken;
    int piercedFaceCount = 0;
    int relievedVertexCount = 0;
    double maxOuterSkinDriftMm = 0.0;                  // Guaranteed <= 0.02 mm (0.0 mm outer skin lock)
    double maxTransitionSlopeMeasuredMm = 0.0;         // Max |t_target[u] - t_target[v]| across edges
    std::unordered_map<int, double> meanThicknessByRegionMm;
    std::unordered_map<int, double> coreThicknessByRegionMm; // Interior non-seam faces per region
};

class SubDPowerShellOps {
public:
    static PowerShellResult shell(const SubDCage& inputCage, const PowerShellOptions& opts = {});
};

} // namespace TubeCAD::SubDCore
