// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeDfmClearance.h
// Layer 2 pure headless DFM clearance analyzers: STL Collision Clearance Map & TIG Torch Accessibility (Spec 10 §4.4).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanTransform.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <QString>
#include <Eigen/Core>
#include <TopoDS_Shape.hxx>

#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <vector>

namespace TubeCAD::TubeCore {

struct StlClearanceContext {
    std::shared_ptr<const Scan::ImmutableRawMesh> rawMesh;
    std::shared_ptr<const Scan::ScanBvh> bvh;
    Scan::ScanTransform transform;
    std::optional<Scan::BoundingBox3f> cropBox;
    std::shared_ptr<const std::vector<uint8_t>> hiddenFlags;

    bool isValid() const noexcept
    {
        return rawMesh && !rawMesh->empty() && bvh && !bvh->empty() &&
               bvh->mesh() == rawMesh && transform.isValid();
    }
};

enum class ClearanceSeverity {
    Collision, // < 0 mm (Red)
    Tight,     // 0 .. tightThresholdMm (Amber)
    Safe       // > tightThresholdMm (Green)
};

struct ClearanceSamplePoint {
    Eigen::Vector3d worldPosition = Eigen::Vector3d::Zero();
    Eigen::Vector3d worldNormal = Eigen::Vector3d::UnitZ();
    double clearanceMm = 0.0;
    ClearanceSeverity severity = ClearanceSeverity::Safe;
    int shapeIndex = 0;
};

struct ClearanceMapReport {
    bool valid = false;
    QString errorCode;
    QString message;
    double minClearanceMm = std::numeric_limits<double>::infinity();
    int collisionCount = 0;
    int tightCount = 0;
    int safeCount = 0;
    std::vector<ClearanceSamplePoint> samples;
};

/**
 * @brief Evaluates signed surface-to-STL clearance across tube frames and brackets against ScanBvh.
 */
class StlCollisionClearanceMap {
public:
    static ClearanceMapReport evaluate(
        const std::vector<TopoDS_Shape>& shapes,
        const StlClearanceContext& stlCtx,
        double sampleStepMm = 4.0,
        double tightThresholdMm = 5.0);
};

struct TigTorchSpec {
    double cupStandoffMm = 5.0;
    double cupDiameterMm = 14.0;
    double handleLengthMm = 120.0;
    double handleDiameterMm = 24.0;
    int seamSampleCount = 24;
};

struct TigSeamPointResult {
    int sampleIndex = 0;
    double seamAngleDeg = 0.0;
    Eigen::Vector3d weldPosition = Eigen::Vector3d::Zero();
    Eigen::Vector3d approachDir = Eigen::Vector3d::UnitZ();
    bool accessible = false;
    double bestBetaDeg = 0.0;
    QString blockerReason;
};

struct TigClearanceReport {
    bool valid = false;
    QString errorCode;
    QString message;
    int totalPoints = 0;
    int accessibleCount = 0;
    int blockedCount = 0;
    bool allAccessible = false;
    std::vector<TigSeamPointResult> points;
};

/**
 * @brief Checks 360-deg TIG torch accessibility (24 weld points every 15 deg, beta in [45, 75] deg,
 *        ceramic cup/handle frustum) against ScanBvh and adjacent obstacle solids (Spec 10 §4.4).
 */
class TigTorchClearanceChecker {
public:
    static TigClearanceReport checkJunction(
        const TubeFrameMember& branch,
        const TubeFrameMember& header,
        const StlClearanceContext* stlCtx,
        const std::vector<TopoDS_Shape>& obstacleShapes,
        const TigTorchSpec& spec = TigTorchSpec{},
        const Eigen::Vector3d* junctionHint = nullptr);
};

} // namespace TubeCAD::TubeCore
