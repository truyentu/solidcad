// libs/TubeCAD.TubeCore/src/TubeFabGeomHelpers.cpp
#include "TubeFabGeomHelpers.h"
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <ShapeFix_Shape.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <gp_Ax2.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>

namespace TubeCAD::TubeCore::detail {

TopoDS_Shape extractLargestSolid(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return TopoDS_Shape();
    if (shape.ShapeType() == TopAbs_SOLID) return shape;
    TopoDS_Shape best;
    double bestVol = -1.0;
    try {
        for (TopExp_Explorer exp(shape, TopAbs_SOLID); exp.More(); exp.Next()) {
            const TopoDS_Shape cand = exp.Current();
            const double vol = TubeSolidBuilder::computeSolidVolumeMm3(cand);
            if (vol > bestVol) {
                bestVol = vol;
                best = cand;
            }
        }
    } catch (const Standard_Failure&) {
        return TopoDS_Shape();
    }
    return best;
}

bool validateOrFixSolid(TopoDS_Shape& shape)
{
    if (shape.IsNull()) return false;
    try {
        TopoDS_Shape solid = extractLargestSolid(shape);
        if (!solid.IsNull() &&
            BRepCheck_Analyzer(solid).IsValid() == Standard_True &&
            TubeSolidBuilder::computeSolidVolumeMm3(solid) > 1e-6) {
            shape = solid;
            return true;
        }
        ShapeFix_Shape fixer(shape);
        fixer.SetPrecision(1e-4);
        fixer.SetMaxTolerance(1e-2);
        fixer.Perform();
        TopoDS_Shape fixed = extractLargestSolid(fixer.Shape());
        if (!fixed.IsNull() &&
            BRepCheck_Analyzer(fixed).IsValid() == Standard_True &&
            TubeSolidBuilder::computeSolidVolumeMm3(fixed) > 1e-6) {
            shape = fixed;
            return true;
        }
    } catch (const Standard_Failure&) {
        return false;
    }
    return false;
}

bool runNonDestructiveCut(const TopoDS_Shape& target, const TopoDS_Shape& tool,
                          double fuzzyMm, TopoDS_Shape& outShape, QString& err)
{
    try {
        BRepBuilderAPI_Copy aCopy(target, Standard_True);
        BRepBuilderAPI_Copy bCopy(tool, Standard_True);
        if (!aCopy.IsDone() || !bCopy.IsDone() || aCopy.Shape().IsNull() || bCopy.Shape().IsNull()) {
            err = QStringLiteral("Failed to copy operands for non-destructive cut.");
            return false;
        }
        TopTools_ListOfShape args, tools;
        args.Append(aCopy.Shape());
        tools.Append(bCopy.Shape());
        BRepAlgoAPI_Cut cut;
        cut.SetArguments(args);
        cut.SetTools(tools);
        cut.SetFuzzyValue(fuzzyMm);
        cut.SetNonDestructive(Standard_True);
        cut.Build();
        if (!cut.IsDone() || cut.HasErrors() || cut.Shape().IsNull()) {
            err = QStringLiteral("OCCT non-destructive BRepAlgoAPI_Cut failed.");
            return false;
        }
        outShape = cut.Shape();
        return true;
    } catch (const Standard_Failure& ex) {
        err = QStringLiteral("OCCT cut exception: %1").arg(ex.GetMessageString());
        return false;
    }
}

bool runNonDestructiveFuse(const TopoDS_Shape& target, const TopoDS_Shape& tool,
                           double fuzzyMm, TopoDS_Shape& outShape, QString& err)
{
    try {
        BRepBuilderAPI_Copy aCopy(target, Standard_True);
        BRepBuilderAPI_Copy bCopy(tool, Standard_True);
        if (!aCopy.IsDone() || !bCopy.IsDone() || aCopy.Shape().IsNull() || bCopy.Shape().IsNull()) {
            err = QStringLiteral("Failed to copy operands for non-destructive fuse.");
            return false;
        }
        TopTools_ListOfShape args, tools;
        args.Append(aCopy.Shape());
        tools.Append(bCopy.Shape());
        BRepAlgoAPI_Fuse fuse;
        fuse.SetArguments(args);
        fuse.SetTools(tools);
        fuse.SetFuzzyValue(fuzzyMm);
        fuse.SetNonDestructive(Standard_True);
        fuse.Build();
        if (!fuse.IsDone() || fuse.HasErrors() || fuse.Shape().IsNull()) {
            err = QStringLiteral("OCCT non-destructive BRepAlgoAPI_Fuse failed.");
            return false;
        }
        outShape = fuse.Shape();
        return true;
    } catch (const Standard_Failure& ex) {
        err = QStringLiteral("OCCT fuse exception: %1").arg(ex.GetMessageString());
        return false;
    }
}

bool makeOrientedBoxSolid(const Eigen::Vector3d& corner,
                          const Eigen::Vector3d& xDir,
                          const Eigen::Vector3d& zDir,
                          double dx, double dy, double dz,
                          TopoDS_Shape& outBox, QString& err)
{
    if (!corner.allFinite() || !xDir.allFinite() || !zDir.allFinite() ||
        xDir.norm() <= 1e-9 || zDir.norm() <= 1e-9 ||
        xDir.normalized().cross(zDir.normalized()).norm() <= 1e-6) {
        err = QStringLiteral("Box frame origin and axes must be finite and non-collinear.");
        return false;
    }
    if (!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(dz) ||
        dx <= 1e-4 || dy <= 1e-4 || dz <= 1e-4) {
        err = QStringLiteral("Box extents must be finite and strictly positive.");
        return false;
    }
    try {
        const gp_Ax2 ax(toOcctPnt(corner), toOcctDir(zDir), toOcctDir(xDir));
        BRepPrimAPI_MakeBox maker(ax, dx, dy, dz);
        maker.Build();
        if (!maker.IsDone() || maker.Shape().IsNull()) {
            err = QStringLiteral("OCCT BRepPrimAPI_MakeBox failed.");
            return false;
        }
        outBox = maker.Shape();
        return true;
    } catch (const Standard_Failure& ex) {
        err = QStringLiteral("OCCT box exception: %1").arg(ex.GetMessageString());
        return false;
    }
}

bool makeCylinderSolidSafe(const Eigen::Vector3d& start,
                           const Eigen::Vector3d& dir,
                           double radiusMm, double lengthMm,
                           TopoDS_Shape& outCyl, QString& err)
{
    if (!start.allFinite() || !dir.allFinite() || dir.norm() <= 1e-9) {
        err = QStringLiteral("Cylinder origin and direction must be finite and non-zero.");
        return false;
    }
    if (!std::isfinite(radiusMm) || !std::isfinite(lengthMm) || radiusMm <= 1e-4 || lengthMm <= 1e-4) {
        err = QStringLiteral("Cylinder radius and length must be strictly positive.");
        return false;
    }
    try {
        const gp_Ax2 ax(toOcctPnt(start), toOcctDir(dir));
        BRepPrimAPI_MakeCylinder maker(ax, radiusMm, lengthMm);
        maker.Build();
        if (!maker.IsDone() || maker.Shape().IsNull()) {
            err = QStringLiteral("OCCT BRepPrimAPI_MakeCylinder failed.");
            return false;
        }
        outCyl = maker.Shape();
        return true;
    } catch (const Standard_Failure& ex) {
        err = QStringLiteral("OCCT cylinder exception: %1").arg(ex.GetMessageString());
        return false;
    }
}

TubeArmSpan resolveTubeArmSpan(const TubeFrameMember& tube,
                               const Eigen::Vector3d& ptOnTube,
                               int segIdx, bool segIsArc,
                               const Eigen::Vector3d& fallbackTan,
                               bool flipDir)
{
    TubeArmSpan info;
    info.dir = (fallbackTan.norm() > 1e-9)
        ? Eigen::Vector3d(fallbackTan.normalized())
        : Eigen::Vector3d::UnitX();

    Eigen::Vector3d pStart = Eigen::Vector3d::Zero();
    Eigen::Vector3d pEnd = Eigen::Vector3d::UnitX();
    if (tube.kind == TubeMemberKind::CutWeldMember) {
        pStart = tube.cutWeldSpec.startPoint;
        pEnd = tube.cutWeldSpec.endPoint;
        info.hasSegment = true;
    } else if (!segIsArc) {
        for (const BendSegmentGeometry& seg : tube.bentValidation.straightSegments) {
            if (seg.segmentIndex == segIdx && seg.lengthMm > 1e-4) {
                pStart = seg.pStart;
                pEnd = seg.pEnd;
                info.hasSegment = true;
                break;
            }
        }
    } else {
        for (const BendSegmentGeometry& arc : tube.bentValidation.bendArcs) {
            if (arc.segmentIndex == segIdx) {
                const double dIn = (ptOnTube - arc.pTangentIn).norm();
                const double dOut = (ptOnTube - arc.pTangentOut).norm();
                if (dIn > dOut) info.dir = -info.dir;
                break;
            }
        }
    }

    if (info.hasSegment) {
        const Eigen::Vector3d delta = pEnd - pStart;
        const double len = delta.norm();
        if (len > 1e-6) {
            const Eigen::Vector3d segDir = delta / len;
            const double proj = (ptOnTube - pStart).dot(segDir);
            double pos = std::max(0.0, len - proj);
            double neg = std::max(0.0, proj);
            if (pos >= neg) {
                info.dir = segDir;
            } else {
                info.dir = -segDir;
                std::swap(pos, neg);
            }
            info.availPosMm = pos;
            info.availNegMm = neg;
        }
    }

    if (flipDir) {
        info.dir = -info.dir;
        std::swap(info.availPosMm, info.availNegMm);
    }
    return info;
}

} // namespace TubeCAD::TubeCore::detail
