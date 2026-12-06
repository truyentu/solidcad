// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/OpenSubdivEvaluator.h
// Layer 1 concrete double-precision OpenSubdiv v3.8.0 evaluator (Bfr + Far::LimitStencil + PatchTable).
#pragma once

#include <TubeCAD/SubDCore/ISubDEvaluator.h>

#include <memory>

namespace TubeCAD::SubDCore {

class OpenSubdivEvaluator final : public ISubDEvaluator {
public:
    OpenSubdivEvaluator();
    ~OpenSubdivEvaluator() override;

    OpenSubdivEvaluator(const OpenSubdivEvaluator&) = delete;
    OpenSubdivEvaluator& operator=(const OpenSubdivEvaluator&) = delete;
    OpenSubdivEvaluator(OpenSubdivEvaluator&&) noexcept;
    OpenSubdivEvaluator& operator=(OpenSubdivEvaluator&&) noexcept;

    bool initialize(const SubDCage& cage,
                    const PatchExportOptions& opts = {},
                    std::string* errorOut = nullptr) override;

    bool updateControlVertices(const std::vector<Eigen::Vector3d>& newVertices,
                               std::string* errorOut = nullptr);

    bool isInitialized() const noexcept override;
    int numBaseFaces() const noexcept override;
    int numPtexFaces() const noexcept override;

    bool evaluateBfrFace(int baseFaceIdx, double u, double v,
                         LimitSample& outSample,
                         bool need2ndDerivs = false) const override;

    bool evaluateBfrFaceBatch(int baseFaceIdx,
                              const std::vector<std::pair<double, double>>& uvs,
                              std::vector<LimitSample>& outSamples,
                              bool need2ndDerivs = false) const;

    bool evaluateBfrStencil(int baseFaceIdx, double u, double v,
                            LimitStencilRow& outStencil,
                            bool need2ndDerivs = false) const override;

    bool evaluateBfrFaceStencils(int baseFaceIdx,
                                 const std::vector<std::pair<double, double>>& uvs,
                                 std::vector<LimitStencilRow>& outStencils,
                                 bool need2ndDerivs = false) const;

    bool buildLimitStencils(const std::vector<LimitEvalCoord>& coords,
                            std::vector<LimitStencilRow>& outRows,
                            bool need2ndDerivs = true,
                            std::string* errorOut = nullptr) const override;

    bool extractBSplinePatches(std::vector<BSplinePatchData>& outPatches,
                               std::string* errorOut = nullptr) const override;

    bool subdivideUniformOnce(SubDCage& outSubdivided,
                              std::string* errorOut = nullptr) const override;

    // Evaluate the exact limit surface via Far::PatchTable / PatchMap at (ptexFace, s, t)
    bool evaluatePtexPoint(int ptexFaceId, double s, double t,
                           LimitSample& outSample) const;

    // Helper: reflect 4-bit phantom boundary control points in-place on a 4x4 B-Spline grid
    static void applyPhantomBoundaryReflection(uint8_t boundaryMask,
                                               std::array<Eigen::Vector3d, 16>& poles) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace TubeCAD::SubDCore
