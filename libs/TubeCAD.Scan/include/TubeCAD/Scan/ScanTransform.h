// libs/TubeCAD.Scan/include/TubeCAD/Scan/ScanTransform.h
// Layer 1 pure C++17 + Eigen3 scan scale and rigid alignment transform (ZERO VTK/Qt/OCCT).
#pragma once

#include <Eigen/Core>
#include <Eigen/LU>

#include <cmath>

namespace TubeCAD::Scan {

/**
 * @brief Non-destructive scan transform: world = alignmentMatrix * (scale * raw).
 * Keeps ImmutableRawMesh untouched (SC-G0-03) across scaling and 3-2-1 alignment.
 */
struct ScanTransform {
    double scale = 1.0;
    Eigen::Matrix4d alignmentMatrix = Eigen::Matrix4d::Identity();

    bool isValid() const noexcept
    {
        if (!std::isfinite(scale) || scale <= 1e-12 || !alignmentMatrix.allFinite()) {
            return false;
        }
        const double det = alignmentMatrix.block<3, 3>(0, 0).determinant();
        return std::isfinite(det) && std::abs(det) > 1e-12;
    }

    Eigen::Matrix4d worldMatrix() const noexcept
    {
        if (!isValid()) return Eigen::Matrix4d::Identity();
        Eigen::Matrix4d m = Eigen::Matrix4d::Identity();
        m.block<3, 3>(0, 0) = alignmentMatrix.block<3, 3>(0, 0) * scale;
        m.block<3, 1>(0, 3) = alignmentMatrix.block<3, 1>(0, 3);
        return m;
    }

    bool tryInverseWorldMatrix(Eigen::Matrix4d& outInv) const noexcept
    {
        if (!isValid()) return false;
        const Eigen::Matrix3d invLinear =
            alignmentMatrix.block<3, 3>(0, 0).inverse() * (1.0 / scale);
        if (!invLinear.allFinite()) return false;
        Eigen::Matrix4d inv = Eigen::Matrix4d::Identity();
        inv.block<3, 3>(0, 0) = invLinear;
        inv.block<3, 1>(0, 3) = -invLinear * alignmentMatrix.block<3, 1>(0, 3);
        if (!inv.allFinite()) return false;
        outInv = inv;
        return true;
    }

    Eigen::Matrix4d inverseWorldMatrix() const noexcept
    {
        Eigen::Matrix4d inv = Eigen::Matrix4d::Identity();
        return tryInverseWorldMatrix(inv) ? inv : Eigen::Matrix4d::Identity();
    }

    Eigen::Vector3d rawToWorld(const Eigen::Vector3d& rawPoint) const noexcept
    {
        if (!rawPoint.allFinite()) return Eigen::Vector3d::Zero();
        if (!isValid()) return rawPoint;
        return alignmentMatrix.block<3, 3>(0, 0) * (rawPoint * scale) +
               alignmentMatrix.block<3, 1>(0, 3);
    }

    Eigen::Vector3d worldToRaw(const Eigen::Vector3d& worldPoint) const noexcept
    {
        if (!worldPoint.allFinite()) return Eigen::Vector3d::Zero();
        Eigen::Matrix4d inv;
        if (!tryInverseWorldMatrix(inv)) return worldPoint;
        return inv.block<3, 3>(0, 0) * worldPoint + inv.block<3, 1>(0, 3);
    }

    Eigen::Vector3d rawNormalToWorld(const Eigen::Vector3d& rawNormal) const noexcept
    {
        if (!rawNormal.allFinite() || rawNormal.squaredNorm() <= 1e-24) {
            return Eigen::Vector3d::Zero();
        }
        if (!isValid()) return rawNormal.normalized();
        const Eigen::Vector3d transformed =
            alignmentMatrix.block<3, 3>(0, 0).inverse().transpose() * rawNormal;
        const double len = transformed.norm();
        if (!std::isfinite(len) || len <= 1e-12) return Eigen::Vector3d::Zero();
        return transformed / len;
    }

    bool worldRayToRaw(const Eigen::Vector3d& worldOrigin,
                       const Eigen::Vector3d& worldDir,
                       Eigen::Vector3d& outRawOrigin,
                       Eigen::Vector3d& outRawDir) const noexcept
    {
        if (!worldOrigin.allFinite() || !worldDir.allFinite()) return false;
        const double wDirLen = worldDir.norm();
        if (!std::isfinite(wDirLen) || wDirLen <= 1e-18) return false;
        const Eigen::Vector3d unitWorldDir = worldDir / wDirLen;
        Eigen::Matrix4d inv;
        if (!tryInverseWorldMatrix(inv)) return false;
        const Eigen::Vector3d rawO =
            inv.block<3, 3>(0, 0) * worldOrigin + inv.block<3, 1>(0, 3);
        const Eigen::Vector3d rawD = inv.block<3, 3>(0, 0) * unitWorldDir;
        const double len = rawD.norm();
        if (!rawO.allFinite() || !rawD.allFinite() || !std::isfinite(len) || len <= 1e-18) {
            return false;
        }
        outRawOrigin = rawO;
        outRawDir = rawD / len;
        return outRawDir.allFinite();
    }

    bool isIdentity(double eps = 1e-12) const noexcept
    {
        return isValid() && std::abs(scale - 1.0) <= eps &&
               (alignmentMatrix - Eigen::Matrix4d::Identity()).cwiseAbs().maxCoeff() <= eps;
    }

    void reset() noexcept
    {
        scale = 1.0;
        alignmentMatrix = Eigen::Matrix4d::Identity();
    }
};

} // namespace TubeCAD::Scan
