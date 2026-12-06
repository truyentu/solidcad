// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDCageThickener.h
// Layer 1 pure C++17 + Eigen3 diagnostic control-cage thickening (K-REQ-06, ZERO OCCT/Qt/VTK).
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>

#include <cstdint>
#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

enum class RimProfile : uint8_t {
    SoftBevel = 0, // Recommended default: flatRim = true, rimCrease = 2.5
    Rounded = 1,   // 2-ring smooth rim:   flatRim = false, rimCrease = 0.0
    Flat = 2       // Hard 100% rim:       flatRim = true, rimCrease = 10.0
};

struct ThickenOptions {
    double thicknessMm = 2.5;
    bool inward = true;
    double maxEvenFactor = 2.0;          // Sharp-corner compensation k_even in [1, maxEvenFactor]
    bool enableTukeyFilter = true;       // IRLS Tukey normal smoothing on interior vertices
    bool enableSelfIntersectionGuard = true;
    bool flatRim = true;                 // Legacy direct flag (active when rimCreaseSharpness >= 0.0)
    double rimCreaseSharpness = -1.0;    // < 0.0 delegates to rimProfile; >= 0.0 uses explicit legacy sharpness
    RimProfile rimProfile = RimProfile::SoftBevel;
    double moldClearanceOffsetMm = 0.0;  // Shifts V_base = V + m * n_hat before offsetting opposite skin
    double clampWarnRatio = 0.70;        // Triggers WARN_THICKEN_CLAMPED when t_local < clampWarnRatio * t
};

struct ThickenResult {
    bool ok = false;
    SubDCage closedCage;
    CageTopologyStats stats;
    int clampedVertexCount = 0;
    std::vector<int> clampedVertexIndices;
    std::vector<double> perVertexThicknessMm;
    bool warnClamped = false;
    std::string diagnosticCode;          // "WARN_THICKEN_CLAMPED" when clampedVertexIndices non-empty
    double minMeasuredThicknessMm = 0.0;
    double meanMeasuredThicknessMm = 0.0;
    double maxMeasuredThicknessMm = 0.0;
    double thickenTimeMs = 0.0;
    std::string errorMessage;
};

class SubDCageThickener {
public:
    static ThickenResult thicken(const SubDCage& openCage, const ThickenOptions& opts = {});
};

} // namespace TubeCAD::SubDCore
