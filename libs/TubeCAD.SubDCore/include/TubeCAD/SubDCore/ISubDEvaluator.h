// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/ISubDEvaluator.h
// Layer 1 abstract interface for Catmull-Clark limit surface evaluation and patch export.
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>

#include <Eigen/Core>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

enum class BoundaryInterpolation : uint8_t {
    EdgeOnly = 0,
    EdgeAndCorner = 1
};

struct PatchExportOptions {
    int maxIsolationLevel = 2;
    bool useInfSharpPatch = true;
    BoundaryInterpolation boundaryMode = BoundaryInterpolation::EdgeAndCorner;
};

struct LimitSample {
    Eigen::Vector3d pos = Eigen::Vector3d::Zero();
    Eigen::Vector3d du = Eigen::Vector3d::Zero();
    Eigen::Vector3d dv = Eigen::Vector3d::Zero();
    Eigen::Vector3d duu = Eigen::Vector3d::Zero();
    Eigen::Vector3d duv = Eigen::Vector3d::Zero();
    Eigen::Vector3d dvv = Eigen::Vector3d::Zero();
    Eigen::Vector3d normal = Eigen::Vector3d::Zero();
    bool hasSecondDerivs = false;
};

struct LimitEvalCoord {
    int ptexFaceId = 0;
    double s = 0.5;
    double t = 0.5;
};

struct LimitStencilRow {
    std::vector<int> cvIndices;
    std::vector<double> wP;
    std::vector<double> wDu;
    std::vector<double> wDv;
    std::vector<double> wDuu;
    std::vector<double> wDuv;
    std::vector<double> wDvv;
};

struct BSplinePatchData {
    // OpenSubdiv 4x4 uniform B-Spline pole layout: index = 4*row(v) + col(u)
    std::array<Eigen::Vector3d, 16> controlPoints{};
    std::array<int, 16> controlPointIds{};
    int baseFaceId = -1;
    int ptexFaceId = -1;
    int depth = 0;
    int uIndex = 0;
    int vIndex = 0;
    uint8_t boundaryMask = 0;
    uint8_t transitionMask = 0;
    uint8_t hardCreaseEdgeMask = 0; // bit 0: v=0, bit 1: u=1, bit 2: v=1, bit 3: u=0
    int boundaryGroupTag = 0;
    bool isRegular = true;
    bool nonQuadRoot = false;
};

class ISubDEvaluator {
public:
    virtual ~ISubDEvaluator() = default;

    virtual bool initialize(const SubDCage& cage,
                            const PatchExportOptions& opts = {},
                            std::string* errorOut = nullptr) = 0;

    virtual bool isInitialized() const noexcept = 0;
    virtual int numBaseFaces() const noexcept = 0;
    virtual int numPtexFaces() const noexcept = 0;

    virtual bool evaluateBfrFace(int baseFaceIdx, double u, double v,
                                 LimitSample& outSample,
                                 bool need2ndDerivs = false) const = 0;

    virtual bool evaluateBfrStencil(int baseFaceIdx, double u, double v,
                                    LimitStencilRow& outStencil,
                                    bool need2ndDerivs = false) const = 0;

    virtual bool buildLimitStencils(const std::vector<LimitEvalCoord>& coords,
                                    std::vector<LimitStencilRow>& outRows,
                                    bool need2ndDerivs = true,
                                    std::string* errorOut = nullptr) const = 0;

    virtual bool extractBSplinePatches(std::vector<BSplinePatchData>& outPatches,
                                       std::string* errorOut = nullptr) const = 0;

    virtual bool subdivideUniformOnce(SubDCage& outSubdivided,
                                      std::string* errorOut = nullptr) const = 0;
};

} // namespace TubeCAD::SubDCore
