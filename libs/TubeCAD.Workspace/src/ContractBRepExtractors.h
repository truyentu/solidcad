// libs/TubeCAD.Workspace/src/ContractBRepExtractors.h
// Internal Layer 2 OCCT B-Rep inward bore & planar mount extractors shared by ContractComplianceVerifier & DFM hardening.
#pragma once

#include <TubeCAD/Workspace/ContractComplianceVerifier.h>

#include <Eigen/Core>
#include <QJsonArray>
#include <QString>
#include <QStringList>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Cylinder.hxx>

#include <vector>

namespace TubeCAD::Workspace::detail {

struct InwardCylindricalBore {
    Eigen::Vector3d originMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d axisDir = Eigen::Vector3d::UnitZ();
    double diameterMm = 0.0;
    double axialSpanMm = 0.0;
    double totalAngleRad = 0.0;
    double vMin = 0.0;
    double vMax = 0.0;
};

QJsonArray contractVec3Json(const Eigen::Vector3d& v);
QString normalizeContractId(const QString& s);
QStringList extractAnchorDomainTokens(const QString& anchorName);

double distPointToAxisLine(const Eigen::Vector3d& p,
                           const Eigen::Vector3d& linePt,
                           const Eigen::Vector3d& unitDir) noexcept;

bool isInwardCylindricalFace(const TopoDS_Face& face, const gp_Cylinder& cyl);

std::vector<InwardCylindricalBore> extractInwardCylindricalBores(const TopoDS_Shape& shape);

bool extractBestPlanarMountFace(const std::vector<TopoDS_Shape>& shapes,
                                const Eigen::Vector3d& expectedOrigin,
                                const Eigen::Vector3d& expectedAxis,
                                Eigen::Vector3d& outOrigin,
                                Eigen::Vector3d& outNormal);

} // namespace TubeCAD::Workspace::detail
