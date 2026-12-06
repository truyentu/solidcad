// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDPrimitivesExt.h
// Layer 1 extended Sub-D primitive builders: Sub-D Loft (>= 2 closed profiles) & Offset Wrap (+12 mm).
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SubDCore/SubDCage.h>

#include <Eigen/Core>

#include <memory>
#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

struct LoftProfileLoop {
    std::string name;
    std::vector<Eigen::Vector3d> points;
    bool closed = true;
};

struct SubDLoftOptions {
    int uSpans = 12;
    int vSpansPerSeg = 2;
    bool closedLoop = false;
    bool alignSeams = true;
    bool requireClosedProfiles = true;
};

struct SubDLoftResult {
    bool ok = false;
    SubDCage cage;
    CageTopologyStats stats;
    std::string diagnosticCode; // "ERR_LOFT_OPEN_OR_MISMATCH" on invalid/open/self-intersecting/<2 profiles
    std::string failedProfileName;
    std::string errorMessage;
};

enum class OffsetWrapCoverage : uint8_t {
    FullWrap = 0,
    HalfSymmetry = 1,
    TopHood = 2
};

struct OffsetWrapOptions {
    double offsetMm = 12.0;
    int targetQuads = 120;
    OffsetWrapCoverage coverage = OffsetWrapCoverage::FullWrap;
    bool useSymmetryPlane = false;
    Eigen::Vector3d symOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d symNormal = Eigen::Vector3d::UnitX();
};

struct OffsetWrapResult {
    bool ok = false;
    SubDCage cage;
    CageTopologyStats stats;
    double minClearanceMm = 0.0;
    std::string errorMessage;
};

class SubDPrimitivesExt {
public:
    static SubDLoftResult makeSubDLoft(const std::vector<LoftProfileLoop>& profiles,
                                       const SubDLoftOptions& opts = {});

    static OffsetWrapResult makeOffsetWrap(const std::shared_ptr<const Scan::ScanBvh>& keepOutBvh,
                                           const OffsetWrapOptions& opts = {});

    static OffsetWrapResult makeOffsetWrapFromBounds(const Scan::BoundingBox3f& bounds,
                                                     const OffsetWrapOptions& opts = {});
};

} // namespace TubeCAD::SubDCore
