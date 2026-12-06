// libs/TubeCAD.SubDCore/src/ShrinkWrapHelpers.h
// Private Layer 1 helpers for ShrinkWrapSolver: spatial hash, hole-rim detection, stencils & regularizer.
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>
#include <TubeCAD/SubDCore/SubDCage.h>

#include <Eigen/Core>
#include <Eigen/SparseCore>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace TubeCAD::SubDCore::Detail {

struct GridKey {
    int64_t x = 0, y = 0, z = 0;
    bool operator==(const GridKey& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};

struct GridKeyHash {
    size_t operator()(const GridKey& k) const noexcept
    {
        uint64_t h = static_cast<uint64_t>(k.x) * 73856093ULL
                   ^ static_cast<uint64_t>(k.y) * 19349663ULL
                   ^ static_cast<uint64_t>(k.z) * 83492791ULL;
        h ^= (h >> 33);
        h *= 0xff51afd7ed558ccdULL;
        return static_cast<size_t>(h ^ (h >> 33));
    }
};

class PointSpatialHash {
public:
    PointSpatialHash(const std::vector<Eigen::Vector3d>& pts, double cellSize);
    bool empty() const noexcept { return m_buckets.empty(); }
    bool hasPointWithin(const Eigen::Vector3d& q, double radius) const;

private:
    GridKey keyOf(const Eigen::Vector3d& p) const;
    double m_invCell = 1.0;
    std::unordered_map<GridKey, std::vector<Eigen::Vector3d>, GridKeyHash> m_buckets;
};

struct BoundaryTriple {
    int prev = -1;
    int curr = -1;
    int next = -1;
};

struct SampleSpec {
    int baseFace = 0;
    double u = 0.5;
    double v = 0.5;
    bool isBoundary = false;
    LimitStencilRow stencil;
};

std::vector<BoundaryTriple> extractSmoothBoundaryTriples(const SubDCage& cage);
double computeCageArea(const SubDCage& cage);
std::vector<Eigen::Vector3d> detectInteriorHoleRimPointsImpl(const Scan::ImmutableRawMesh& mesh,
                                                             double weldTolMm);

Eigen::Vector3d computeFaceNewell(const std::vector<Eigen::Vector3d>& V, const std::vector<int>& f);
bool isFaceStepSafe(const std::vector<Eigen::Vector3d>& prevV,
                    const std::vector<Eigen::Vector3d>& candV,
                    const std::vector<int>& f,
                    const Eigen::Vector3d& prevFaceN);

void buildSampleStencils(const SubDCage& cage,
                         const OpenSubdivEvaluator& eval,
                         int samplesPerAxis,
                         std::vector<SampleSpec>& outSamples);

Eigen::SparseMatrix<double> buildConstantRegularizer(
    const SubDCage& cage,
    const std::vector<SampleSpec>& samples,
    const std::vector<BoundaryTriple>& bdyTriples,
    const std::vector<bool>& isBdyVert,
    const std::vector<Eigen::Vector3d>& initVertNormals,
    const std::vector<Eigen::Vector3d>& initVerts,
    const ShrinkWrapOptions& opts,
    double wLmSq,
    Eigen::VectorXd& outAtbBdyTan,
    const std::vector<bool>* freePullAnchorMask = nullptr);

} // namespace TubeCAD::SubDCore::Detail
