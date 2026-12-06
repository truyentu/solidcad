// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDFastTessellator.h
// Layer 1 pre-baked OpenSubdiv::Far::LimitStencilTable real-time evaluator + Draft Angle classifier.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/SubDCore/ISubDEvaluator.h>
#include <TubeCAD/SubDCore/SubDCage.h>

#include <Eigen/Core>

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

enum class DraftBand : uint8_t {
    SafeGreen = 0,     // draftAngleDeg >= minDraftAngleDeg
    MarginalYellow = 1,// 0.0 <= draftAngleDeg < minDraftAngleDeg
    UndercutRed = 2    // draftAngleDeg < 0.0
};

enum class FastTessDisplayMode : uint8_t {
    SmoothLimit = 0,
    BoxCage = 1
};

struct FastTessOptions {
    int samplesPerFaceAxis = 4; // 4x4 display quads per base quad (5x5 sample grid)
    int maxIsolationLevel = 3;  // Smooth EV isolation (matching Bfr ApproxLevelSmooth = 3)
    int sharpIsolationLevel = 6;// Semi-sharp crease isolation (matching Bfr ApproxLevelSharp = 6)
    BoundaryInterpolation boundaryMode = BoundaryInterpolation::EdgeAndCorner;
};

struct DraftAnalysisResult {
    bool ok = false;
    bool warnDraftUndercut = false;
    std::string diagnosticCode; // "WARN_DRAFT_UNDERCUT" when undercutVertexCount > 0
    size_t safeGreenCount = 0;
    size_t marginalYellowCount = 0;
    size_t undercutRedCount = 0;
    double undercutAreaRatio = 0.0;
    double minDraftAngleDeg = 0.0;
    double maxDraftAngleDeg = 0.0;
    double evalTimeMs = 0.0;
};

struct FastTessMesh {
    std::vector<Eigen::Vector3d> positions;
    std::vector<Eigen::Vector3d> normals;
    std::vector<double> draftAnglesDeg;
    std::vector<DraftBand> draftBands;
    std::vector<std::array<int, 4>> quadIndices;
    std::vector<int> displayQuadBaseFace;
    std::vector<int> sampleBaseFace;
    std::vector<std::pair<double, double>> sampleUvs;
    double lastUpdateMs = 0.0;
};

/**
 * @brief Pre-baked OpenSubdiv::Far::LimitStencilTableReal<double> tessellator for >= 60 FPS Sub-D editing.
 *
 * initialize() builds the stencil table once on topology change.
 * updatePositions() executes O(|stencils|) value & derivative updates with ZERO heap allocations
 * in the hot-loop (< 4 ms target for 1,200 quads at 4x4 sampling) and matches Bfr::Surface<double>
 * to <= 1e-6 mm position and <= 1e-4 deg normal accuracy.
 */
class SubDFastTessellator {
public:
    SubDFastTessellator();
    ~SubDFastTessellator();

    SubDFastTessellator(const SubDFastTessellator&) = delete;
    SubDFastTessellator& operator=(const SubDFastTessellator&) = delete;
    SubDFastTessellator(SubDFastTessellator&&) noexcept;
    SubDFastTessellator& operator=(SubDFastTessellator&&) noexcept;

    bool initialize(const SubDCage& cage,
                    const FastTessOptions& opts = {},
                    std::string* errorOut = nullptr);

    // Zero-heap-allocation hot-loop update when only control vertex positions change.
    bool updatePositions(const std::vector<Eigen::Vector3d>& controlVertices,
                         std::string* errorOut = nullptr);

    // Fast toggle between SmoothLimit and BoxCage display modes (< 4 ms, 0 heap alloc).
    bool setDisplayMode(FastTessDisplayMode mode,
                        const std::vector<Eigen::Vector3d>& controlVertices,
                        std::string* errorOut = nullptr);

    // Computes per-vertex draft angle in degrees: asin(clamp(n . d_pull, -1, 1)) * 180 / pi.
    DraftAnalysisResult computeDraftAngles(const Eigen::Vector3d& pullDirection,
                                           double minDraftAngleDeg = 2.0);

    bool isInitialized() const noexcept;
    FastTessDisplayMode displayMode() const noexcept;
    size_t controlVertexCount() const noexcept;
    size_t stencilCount() const noexcept;
    size_t displayQuadCount() const noexcept;
    const FastTessMesh& mesh() const noexcept;
    const FastTessMesh& boxMesh() const noexcept;
    const FastTessMesh& activeMesh() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace TubeCAD::SubDCore
