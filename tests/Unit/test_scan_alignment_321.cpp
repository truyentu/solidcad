// tests/Unit/test_scan_alignment_321.cpp
// Headless Layer-1 TDD for 3-2-1 rigid vehicle alignment & Symmetric ICP symmetry plane.

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanAlignment.h>
#include <TubeCAD/Scan/ScanBvh.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <vector>

namespace {

using namespace TubeCAD::Scan;

constexpr double kPi = 3.14159265358979323846;

void pushTriTransformed(std::vector<float>& verts,
                        const Eigen::Matrix3d& rot,
                        const Eigen::Vector3d& trans,
                        const Eigen::Vector3d& a,
                        const Eigen::Vector3d& b,
                        const Eigen::Vector3d& c)
{
    const Eigen::Vector3d ta = rot * a + trans;
    const Eigen::Vector3d tb = rot * b + trans;
    const Eigen::Vector3d tc = rot * c + trans;
    verts.push_back(static_cast<float>(ta.x())); verts.push_back(static_cast<float>(ta.y())); verts.push_back(static_cast<float>(ta.z()));
    verts.push_back(static_cast<float>(tb.x())); verts.push_back(static_cast<float>(tb.y())); verts.push_back(static_cast<float>(tb.z()));
    verts.push_back(static_cast<float>(tc.x())); verts.push_back(static_cast<float>(tc.y())); verts.push_back(static_cast<float>(tc.z()));
}

void appendSubdividedBox(std::vector<float>& verts,
                         const Eigen::Matrix3d& rot,
                         const Eigen::Vector3d& trans,
                         const Eigen::Vector3d& lo,
                         const Eigen::Vector3d& hi,
                         int segs)
{
    auto emitFace = [&](const Eigen::Vector3d& o, const Eigen::Vector3d& du, const Eigen::Vector3d& dv) {
        for (int i = 0; i < segs; ++i) {
            const double u0 = static_cast<double>(i) / static_cast<double>(segs);
            const double u1 = static_cast<double>(i + 1) / static_cast<double>(segs);
            for (int j = 0; j < segs; ++j) {
                const double v0 = static_cast<double>(j) / static_cast<double>(segs);
                const double v1 = static_cast<double>(j + 1) / static_cast<double>(segs);
                const Eigen::Vector3d p00 = o + u0 * du + v0 * dv;
                const Eigen::Vector3d p10 = o + u1 * du + v0 * dv;
                const Eigen::Vector3d p11 = o + u1 * du + v1 * dv;
                const Eigen::Vector3d p01 = o + u0 * du + v1 * dv;
                pushTriTransformed(verts, rot, trans, p00, p10, p11);
                pushTriTransformed(verts, rot, trans, p00, p11, p01);
            }
        }
    };

    const Eigen::Vector3d dx(hi.x() - lo.x(), 0.0, 0.0);
    const Eigen::Vector3d dy(0.0, hi.y() - lo.y(), 0.0);
    const Eigen::Vector3d dz(0.0, 0.0, hi.z() - lo.z());
    emitFace(lo, dy, dx);
    emitFace(lo + dz, dx, dy);
    emitFace(lo, dx, dz);
    emitFace(lo + dy, dz, dx);
    emitFace(lo, dz, dy);
    emitFace(lo + dx, dy, dz);
}

// Build a synthetic vehicle frame symmetric strictly about local Y = 0, then transform by (rot, trans).
std::shared_ptr<const ImmutableRawMesh> buildRotatedSymmetricFrame(const Eigen::Matrix3d& rot,
                                                                   const Eigen::Vector3d& trans)
{
    std::vector<float> verts;
    // Left & right longitudinal chassis rails (y = -180..-140 and +140..+180)
    appendSubdividedBox(verts, rot, trans, {-300.0, -180.0, 0.0}, {420.0, -140.0, 40.0}, 4);
    appendSubdividedBox(verts, rot, trans, {-300.0,  140.0, 0.0}, {420.0,  180.0, 40.0}, 4);
    // Left & right rear pillars (asymmetric in X so Y=0 is the unique bilateral plane)
    appendSubdividedBox(verts, rot, trans, {-260.0, -175.0, 40.0}, {-210.0, -145.0, 260.0}, 3);
    appendSubdividedBox(verts, rot, trans, {-260.0,  145.0, 40.0}, {-210.0,  175.0, 260.0}, 3);
    // Left & right front shock towers (different height/X than rear pillars)
    appendSubdividedBox(verts, rot, trans, {280.0, -195.0, 40.0}, {340.0, -135.0, 170.0}, 3);
    appendSubdividedBox(verts, rot, trans, {280.0,  135.0, 40.0}, {340.0,  195.0, 170.0}, 3);
    // Symmetric front & rear crossbars spanning across Y = 0
    appendSubdividedBox(verts, rot, trans, {360.0, -140.0, 10.0}, {400.0, 140.0, 35.0}, 3);
    appendSubdividedBox(verts, rot, trans, {-250.0, -145.0, 220.0}, {-220.0, 145.0, 255.0}, 3);
    return ImmutableRawMesh::fromTriangleSoup(verts, {});
}

void testAlign321OrthonormalityAndFlips()
{
    std::cout << "[1/4] Testing Align321 orthonormality, right-handedness, origin & flips...\n";

    const Eigen::Vector3d primaryNormal(0.3, -0.5, 0.8);
    const Eigen::Vector3d secondaryDir(1.2, 0.7, 0.4);
    const Eigen::Vector3d origin(123.4, -56.7, 89.1);

    const Align321Result res = computeAlign321(primaryNormal, secondaryDir, origin);
    assert(res.ok && res.errorCode.empty());

    const Eigen::Matrix3d R = res.alignmentMatrix.block<3, 3>(0, 0);
    const Eigen::Vector3d t = res.alignmentMatrix.block<3, 1>(0, 3);

    // Orthonormality & det(R) == +1
    assert((R.transpose() * R - Eigen::Matrix3d::Identity()).cwiseAbs().maxCoeff() <= 1e-12);
    assert((R * R.transpose() - Eigen::Matrix3d::Identity()).cwiseAbs().maxCoeff() <= 1e-12);
    assert(std::abs(R.determinant() - 1.0) <= 1e-12);

    // Origin maps to (0,0,0)
    const Eigen::Vector3d mappedOrigin = R * origin + t;
    assert(mappedOrigin.norm() <= 1e-9);

    // Primary normal maps to (0,0,1)
    const Eigen::Vector3d mappedPrimary = R * primaryNormal.normalized();
    assert((mappedPrimary - Eigen::Vector3d(0.0, 0.0, 1.0)).norm() <= 1e-9);

    // Projected secondary axis maps strictly to +X (y=0, z=0)
    const Eigen::Vector3d zUnit = primaryNormal.normalized();
    const Eigen::Vector3d secProj = (secondaryDir - secondaryDir.dot(zUnit) * zUnit).normalized();
    const Eigen::Vector3d mappedSecProj = R * secProj;
    assert(std::abs(mappedSecProj.x() - 1.0) <= 1e-9);
    assert(std::abs(mappedSecProj.y()) <= 1e-9);
    assert(std::abs(mappedSecProj.z()) <= 1e-9);

    // Flip flags keep right-handed rigid basis
    const Align321Result flipped = computeAlign321(primaryNormal, secondaryDir, origin, true, true);
    assert(flipped.ok);
    const Eigen::Matrix3d Rf = flipped.alignmentMatrix.block<3, 3>(0, 0);
    assert((Rf.transpose() * Rf - Eigen::Matrix3d::Identity()).cwiseAbs().maxCoeff() <= 1e-12);
    assert(std::abs(Rf.determinant() - 1.0) <= 1e-12);
    assert((Rf * (-zUnit) - Eigen::Vector3d(0.0, 0.0, 1.0)).norm() <= 1e-9);
    assert((Rf * (-secProj) - Eigen::Vector3d(1.0, 0.0, 0.0)).norm() <= 1e-9);
    std::cout << "  PASS: Align321 right-handed orthonormal rigid transform verified.\n";
}

void testAlign321ParallelAndInvalidRejection()
{
    std::cout << "[2/4] Testing Align321 ERR_PARALLEL_AXES & invalid input rejection...\n";

    const Eigen::Vector3d zAxis(0.0, 0.0, 1.0);
    const double rad5 = 5.0 * kPi / 180.0;
    const Eigen::Vector3d nearParallel(std::sin(rad5), 0.0, std::cos(rad5)); // |dot| = 0.9962 > 0.985
    const Align321Result r5 = computeAlign321(zAxis, nearParallel, Eigen::Vector3d::Zero());
    assert(!r5.ok);
    assert(r5.errorCode == "ERR_PARALLEL_AXES");

    const Align321Result rAnti = computeAlign321(zAxis, -nearParallel, Eigen::Vector3d::Zero());
    assert(!rAnti.ok && rAnti.errorCode == "ERR_PARALLEL_AXES");

    const double rad12 = 12.0 * kPi / 180.0;
    const Eigen::Vector3d okAxis(std::sin(rad12), 0.0, std::cos(rad12)); // |dot| = 0.9781 < 0.985
    assert(computeAlign321(zAxis, okAxis, Eigen::Vector3d::Zero()).ok);

    assert(!computeAlign321(Eigen::Vector3d::Zero(), {1.0, 0.0, 0.0}, Eigen::Vector3d::Zero()).ok);
    assert(!computeAlign321(zAxis, Eigen::Vector3d::Zero(), Eigen::Vector3d::Zero()).ok);
    assert(!computeAlign321({std::numeric_limits<double>::quiet_NaN(), 0.0, 1.0}, {1.0, 0.0, 0.0}, Eigen::Vector3d::Zero()).ok);
    std::cout << "  PASS: Align321 parallel (5 deg) and degenerate rejections verified.\n";
}

void testSymmetryPlaneExactMidplane()
{
    std::cout << "[3/4] Testing SymmetryPlane exact midplane & degenerate guard...\n";

    const Eigen::Vector3d trueOrigin(10.0, -25.0, 40.0);
    const Eigen::Vector3d trueNormal = Eigen::Vector3d(0.4, 0.85, -0.34).normalized();
    const Eigen::Vector3d pL = trueOrigin - 75.0 * trueNormal;
    const Eigen::Vector3d pR = trueOrigin + 75.0 * trueNormal;

    const SymmetryPlaneResult exact = computeSymmetryPlane(pL, pR);
    assert(exact.ok);
    assert((exact.origin - trueOrigin).norm() <= 1e-12);
    assert((exact.normal - trueNormal).norm() <= 1e-12);
    assert(exact.iterationsPerformed == 0);

    // Coincident and NaN rejection
    assert(!computeSymmetryPlane(trueOrigin, trueOrigin).ok);
    assert(!computeSymmetryPlane({std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0}, pR).ok);
    std::cout << "  PASS: SymmetryPlane exact midplane & coincident guards verified.\n";
}

void testSymmetryPlaneSymmetricIcpRecovery()
{
    std::cout << "[4/4] Testing SymmetryPlane Symmetric ICP on rotated symmetric frame...\n";

    const Eigen::Matrix3d rot =
        (Eigen::AngleAxisd(23.0 * kPi / 180.0, Eigen::Vector3d::UnitZ()) *
         Eigen::AngleAxisd(-17.0 * kPi / 180.0, Eigen::Vector3d::UnitY()) *
         Eigen::AngleAxisd(31.0 * kPi / 180.0, Eigen::Vector3d::UnitX())).toRotationMatrix();
    const Eigen::Vector3d trans(250.0, -180.0, 95.0);

    auto raw = buildRotatedSymmetricFrame(rot, trans);
    assert(raw != nullptr && raw->triangleCount() > 300ULL);
    const uint64_t digestBefore = raw->contentDigest64();
    auto bvh = ScanBvh::build(raw);
    assert(bvh != nullptr && !bvh->empty());

    const Eigen::Vector3d trueOrigin = trans;
    const Eigen::Vector3d trueNormal = (rot * Eigen::Vector3d::UnitY()).normalized();

    // Perturb initial left/right picks by ~4 deg tilt and ~6 mm lateral shift
    const Eigen::Vector3d pL = rot * Eigen::Vector3d(-12.0, -154.0, 22.0) + trans;
    const Eigen::Vector3d pR = rot * Eigen::Vector3d( 14.0,  166.0, 15.0) + trans;

    const SymmetryPlaneResult icp = computeSymmetryPlane(pL, pR, raw.get(), bvh.get(), nullptr, 5);
    assert(icp.ok);
    assert(icp.iterationsPerformed >= 1);
    assert(icp.usedPairs >= 50U);

    const double dotAbs = std::clamp(std::abs(icp.normal.dot(trueNormal)), 0.0, 1.0);
    const double angErrDeg = std::acos(dotAbs) * (180.0 / kPi);
    const double offsetErrMm = std::abs((icp.origin - trueOrigin).dot(trueNormal));

    std::cout << "  ICP result: iters=" << icp.iterationsPerformed
              << ", usedPairs=" << icp.usedPairs
              << ", angErr=" << std::fixed << std::setprecision(5) << angErrDeg << " deg"
              << ", offsetErr=" << offsetErrMm << " mm"
              << ", rms=" << icp.rmsSymmetryErrorMm << " mm" << std::endl;

    assert(angErrDeg <= 0.1);
    assert(offsetErrMm <= 0.05);
    assert(icp.rmsSymmetryErrorMm <= 0.05);

    // Also verify ICP with a valid cropBox covering the full frame bounds
    const BoundingBox3f crop = raw->bounds();
    const SymmetryPlaneResult icpCropped = computeSymmetryPlane(pL, pR, raw.get(), bvh.get(), &crop, 5);
    assert(icpCropped.ok);
    const double angCrop = std::acos(std::clamp(std::abs(icpCropped.normal.dot(trueNormal)), 0.0, 1.0)) * (180.0 / kPi);
    const double offCrop = std::abs((icpCropped.origin - trueOrigin).dot(trueNormal));
    assert(angCrop <= 0.1);
    assert(offCrop <= 0.05);

    assert(raw->contentDigest64() == digestBefore);
    assert(ImmutableRawMesh::computeDigest64(raw->vertices()) == digestBefore);
    std::cout << "  PASS: Symmetric ICP recovered true plane within <= 0.1 deg & <= 0.05 mm!\n";
}

} // namespace

int main()
{
    testAlign321OrthonormalityAndFlips();
    testAlign321ParallelAndInvalidRejection();
    testSymmetryPlaneExactMidplane();
    testSymmetryPlaneSymmetricIcpRecovery();
    std::cout << "ALL ScanAlignment321Test CHECKS PASSED!\n";
    return 0;
}
