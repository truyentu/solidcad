// libs/TubeCAD.TubeCore/src/TubeFabGeomHelpers.h
// Internal OCCT 7.9.0 safe Boolean/primitive helpers for TubeCAD.TubeCore fabrication modules.
#pragma once

#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <QString>
#include <Eigen/Core>
#include <TopoDS_Shape.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

namespace TubeCAD::TubeCore::detail {

inline gp_Pnt toOcctPnt(const Eigen::Vector3d& v) noexcept
{
    return gp_Pnt(v.x(), v.y(), v.z());
}

inline gp_Dir toOcctDir(const Eigen::Vector3d& v)
{
    return gp_Dir(v.x(), v.y(), v.z());
}

struct TubeArmSpan {
    Eigen::Vector3d dir = Eigen::Vector3d::UnitX();
    double availPosMm = 0.0;
    double availNegMm = 0.0;
    bool hasSegment = false;
};

TopoDS_Shape extractLargestSolid(const TopoDS_Shape& shape);
bool validateOrFixSolid(TopoDS_Shape& shape);

bool runNonDestructiveCut(const TopoDS_Shape& target, const TopoDS_Shape& tool,
                          double fuzzyMm, TopoDS_Shape& outShape, QString& err);

bool runNonDestructiveFuse(const TopoDS_Shape& target, const TopoDS_Shape& tool,
                           double fuzzyMm, TopoDS_Shape& outShape, QString& err);

bool makeOrientedBoxSolid(const Eigen::Vector3d& corner,
                          const Eigen::Vector3d& xDir,
                          const Eigen::Vector3d& zDir,
                          double dx, double dy, double dz,
                          TopoDS_Shape& outBox, QString& err);

bool makeCylinderSolidSafe(const Eigen::Vector3d& start,
                           const Eigen::Vector3d& dir,
                           double radiusMm, double lengthMm,
                           TopoDS_Shape& outCyl, QString& err);

TubeArmSpan resolveTubeArmSpan(const TubeFrameMember& tube,
                               const Eigen::Vector3d& ptOnTube,
                               int segIdx, bool segIsArc,
                               const Eigen::Vector3d& fallbackTan,
                               bool flipDir = false);

} // namespace TubeCAD::TubeCore::detail
