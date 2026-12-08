// libs/TubeCAD.Model/src/Features/SubDSurfaceWave2Ops.h
// Internal Layer 2 helpers for SubDSurfaceFeature Wave 2 pipeline (Dimensions -> LOD -> PowerShell) & SHA-256.
#pragma once

#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>

#include <QCryptographicHash>
#include <QString>

#include <optional>

namespace TubeCAD::Model::detail {

void appendWave2ExtHash(QCryptographicHash& h, const SubDWave2ExtState& ext);

bool applyWave2PreThickenPipeline(
    const SubDCore::SubDCage& baseCage,
    const SubDWave2ExtState& ext,
    const std::optional<SubDCore::SymmetryPlaneSpec>& symmetryPlane,
    SubDCore::SubDCage& outBaseSolvedCage,
    SubDCore::SubDCage& outSurfaceCage,
    double& outDimMaxDistMm,
    double& outDimMaxAngleDeg,
    QString& outDiagCode,
    QString& outError);

bool applyWave2PowerShell(
    const SubDCore::SubDCage& surfaceCage,
    const SubDCore::PowerShellOptions& psOpts,
    SubDCore::SubDCage& outClosedCage,
    QString& outWarnCode,
    QString& outError);

} // namespace TubeCAD::Model::detail
