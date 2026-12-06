// libs/TubeCAD.Model/src/Features/OffsetFaceCylinderOps.cpp
#include <TubeCAD/Model/Features/OffsetFaceCylinderOps.h>

#include <Eigen/Geometry>

#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopAbs_State.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Ax2.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::Model {

namespace {

Eigen::Vector3d toEigen(const gp_Pnt& p) { return {p.X(), p.Y(), p.Z()}; }
Eigen::Vector3d toEigen(const gp_Dir& d) { return {d.X(), d.Y(), d.Z()}; }

double solidVol(const TopoDS_Shape& s)
{
    if (s.IsNull()) return 0.0;
    GProp_GProps p;
    BRepGProp::VolumeProperties(s, p);
    return std::isfinite(p.Mass()) ? p.Mass() : 0.0;
}

Eigen::Vector3d orthoUnit(const Eigen::Vector3d& d)
{
    const Eigen::Vector3d ref = (std::abs(d.z()) < 0.9) ? Eigen::Vector3d::UnitZ() : Eigen::Vector3d::UnitX();
    return d.cross(ref).normalized();
}

bool isPointInsideSolid(const TopoDS_Shape& solidShape, const Eigen::Vector3d& pt)
{
    try {
        BRepClass3d_SolidClassifier cls(solidShape);
        cls.Perform(gp_Pnt(pt.x(), pt.y(), pt.z()), 1e-4);
        return cls.State() == TopAbs_IN;
    } catch (const Standard_Failure&) {
        return false;
    }
}

TopoDS_Shape makeCylSolid(const Eigen::Vector3d& axO, const Eigen::Vector3d& axD,
                          double zStart, double zEnd, double radius)
{
    const double h = zEnd - zStart;
    if (!std::isfinite(h) || h <= 1e-5 || radius <= 1e-5) return TopoDS_Shape();
    const Eigen::Vector3d p0 = axO + axD * zStart;
    const gp_Ax2 ax(gp_Pnt(p0.x(), p0.y(), p0.z()), gp_Dir(axD.x(), axD.y(), axD.z()));
    return BRepPrimAPI_MakeCylinder(ax, radius, h).Shape();
}

TopoDS_Shape tryUnify(const TopoDS_Shape& shape)
{
    try {
        ShapeUpgrade_UnifySameDomain u(shape, Standard_True, Standard_True, Standard_False);
        u.Build();
        if (!u.Shape().IsNull() && BRepCheck_Analyzer(u.Shape()).IsValid() && solidVol(u.Shape()) > 1e-6) {
            return u.Shape();
        }
    } catch (const Standard_Failure&) {
    }
    return shape;
}

} // namespace

bool OffsetFaceCylinderOps::inspectCylindricalFace(const TopoDS_Face& face, CylinderFaceInfo& outInfo)
{
    outInfo = {};
    if (face.IsNull()) return false;
    try {
        BRepAdaptor_Surface surf(face, Standard_True);
        if (surf.GetType() != GeomAbs_Cylinder) return false;
        const gp_Cylinder cyl = surf.Cylinder();
        outInfo.isCylinder = true;
        outInfo.axisOrigin = toEigen(cyl.Axis().Location());
        outInfo.axisDir = toEigen(cyl.Axis().Direction()).normalized();
        outInfo.radiusMm = cyl.Radius();

        Standard_Real uMin = 0, uMax = 0, vMin = 0, vMax = 0;
        BRepTools::UVBounds(face, uMin, uMax, vMin, vMax);
        const double uMid = 0.5 * (uMin + uMax);
        const double vMid = 0.5 * (vMin + vMax);
        gp_Pnt p; gp_Vec du, dv;
        surf.D1(uMid, vMid, p, du, dv);
        gp_Vec n = du.Crossed(dv);
        if (n.Magnitude() <= 1e-12) return false;
        n.Normalize();
        if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
        const Eigen::Vector3d pSurf = toEigen(p);
        const Eigen::Vector3d proj = outInfo.axisOrigin + outInfo.axisDir * ((pSurf - outInfo.axisOrigin).dot(outInfo.axisDir));
        const Eigen::Vector3d radial = pSurf - proj;
        outInfo.isInternalHole = (Eigen::Vector3d(n.X(), n.Y(), n.Z()).dot(radial) < 0.0);

        double z0 = std::numeric_limits<double>::infinity();
        double z1 = -std::numeric_limits<double>::infinity();
        for (TopExp_Explorer vExp(face, TopAbs_VERTEX); vExp.More(); vExp.Next()) {
            const Eigen::Vector3d vp = toEigen(BRep_Tool::Pnt(TopoDS::Vertex(vExp.Current())));
            const double z = (vp - outInfo.axisOrigin).dot(outInfo.axisDir);
            z0 = std::min(z0, z);
            z1 = std::max(z1, z);
        }
        if (!std::isfinite(z0) || !std::isfinite(z1) || (z1 - z0) <= 1e-5) {
            const Eigen::Vector3d pA = toEigen(surf.Value(uMid, vMin));
            const Eigen::Vector3d pB = toEigen(surf.Value(uMid, vMax));
            const double za = (pA - outInfo.axisOrigin).dot(outInfo.axisDir);
            const double zb = (pB - outInfo.axisOrigin).dot(outInfo.axisDir);
            z0 = std::min(za, zb);
            z1 = std::max(za, zb);
        }
        outInfo.zMinMm = z0;
        outInfo.zMaxMm = z1;
        return (outInfo.zMaxMm - outInfo.zMinMm) > 1e-5;
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool OffsetFaceCylinderOps::computeFaceAnchorAndNormal(const TopoDS_Face& face,
                                                       Eigen::Vector3d& outAnchor,
                                                       Eigen::Vector3d& outOutwardNormal)
{
    if (face.IsNull()) return false;
    try {
        Standard_Real uMin = 0, uMax = 0, vMin = 0, vMax = 0;
        BRepTools::UVBounds(face, uMin, uMax, vMin, vMax);
        const double uMid = 0.5 * (uMin + uMax);
        const double vMid = 0.5 * (vMin + vMax);
        BRepAdaptor_Surface surf(face, Standard_True);
        gp_Pnt p; gp_Vec du, dv;
        surf.D1(uMid, vMid, p, du, dv);
        gp_Vec n = du.Crossed(dv);
        if (n.Magnitude() <= 1e-12) return false;
        n.Normalize();
        if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
        outOutwardNormal = {n.X(), n.Y(), n.Z()};
        if (surf.GetType() == GeomAbs_Plane) {
            GProp_GProps sp;
            BRepGProp::SurfaceProperties(face, sp);
            outAnchor = toEigen(sp.CentreOfMass());
        } else {
            outAnchor = toEigen(p);
        }
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool OffsetFaceCylinderOps::applyCylindricalRadialOffset(const TopoDS_Shape& baseShape,
                                                         const TopoDS_Face& cylFace,
                                                         double offsetMm,
                                                         TopoDS_Shape& outShape,
                                                         Handle(BRepTools_History)& outHist,
                                                         QString& errOut)
{
    outHist.Nullify();
    CylinderFaceInfo info;
    if (!inspectCylindricalFace(cylFace, info)) {
        errOut = QStringLiteral("Face is not a valid analytical cylinder");
        return false;
    }

    // Outward-normal Push-Pull convention:
    // +offsetMm adds material along outward normal (boss radius grows, hole radius shrinks)
    // -offsetMm removes material inward (boss radius shrinks, hole radius grows)
    const double rNew = info.isInternalHole ? (info.radiusMm - offsetMm) : (info.radiusMm + offsetMm);
    if (!std::isfinite(rNew) || rNew < 0.1) {
        errOut = QStringLiteral("Target cylinder radius %1 mm is below minimum 0.1 mm").arg(rNew, 0, 'f', 2);
        return false;
    }

    const Eigen::Vector3d radU = orthoUnit(info.axisDir);
    const double probeR = info.isInternalHole ? (0.5 * info.radiusMm) : (0.5 * info.radiusMm);
    const bool minEndOpen = !isPointInsideSolid(baseShape, info.axisOrigin + info.axisDir * (info.zMinMm - 0.15) + radU * probeR);
    const bool maxEndOpen = !isPointInsideSolid(baseShape, info.axisOrigin + info.axisDir * (info.zMaxMm + 0.15) + radU * probeR);
    const double z0Cut = info.zMinMm - (minEndOpen ? 1.0 : 0.0);
    const double z1Cut = info.zMaxMm + (maxEndOpen ? 1.0 : 0.0);

    try {
        TopoDS_Shape rawRes;
        if (info.isInternalHole && rNew > info.radiusMm) {
            // Enlarge hole via coaxial cylinder cut (preserves blind-hole bottom!)
            const TopoDS_Shape cutter = makeCylSolid(info.axisOrigin, info.axisDir, z0Cut, z1Cut, rNew);
            BRepAlgoAPI_Cut cut;
            TopTools_ListOfShape args; args.Append(baseShape);
            TopTools_ListOfShape tools; tools.Append(cutter);
            cut.SetArguments(args); cut.SetTools(tools);
            cut.SetFuzzyValue(1e-4); cut.SetNonDestructive(Standard_True);
            cut.Build();
            if (!cut.IsDone() || cut.HasErrors() || cut.Shape().IsNull()) {
                errOut = QStringLiteral("Cylindrical hole enlargement cut failed");
                return false;
            }
            rawRes = cut.Shape();
            outHist = cut.History();
        } else if (info.isInternalHole && rNew < info.radiusMm) {
            // Shrink hole via annular sleeve fuse (R_old + overlap \ R_new)
            const double rOuter = info.radiusMm + std::min(0.25, 0.25 * (info.radiusMm - rNew) + 0.05);
            const TopoDS_Shape outerC = makeCylSolid(info.axisOrigin, info.axisDir, info.zMinMm, info.zMaxMm, rOuter);
            const TopoDS_Shape innerC = makeCylSolid(info.axisOrigin, info.axisDir, info.zMinMm - 0.5, info.zMaxMm + 0.5, rNew);
            BRepAlgoAPI_Cut mkSleeve(outerC, innerC);
            mkSleeve.SetFuzzyValue(1e-4);
            mkSleeve.Build();
            if (!mkSleeve.IsDone() || mkSleeve.Shape().IsNull()) {
                errOut = QStringLiteral("Failed to construct hole-shrink annular sleeve");
                return false;
            }
            BRepAlgoAPI_Fuse fuse;
            TopTools_ListOfShape args; args.Append(baseShape);
            TopTools_ListOfShape tools; tools.Append(mkSleeve.Shape());
            fuse.SetArguments(args); fuse.SetTools(tools);
            fuse.SetFuzzyValue(1e-4); fuse.SetNonDestructive(Standard_True);
            fuse.Build();
            if (!fuse.IsDone() || fuse.HasErrors() || fuse.Shape().IsNull()) {
                errOut = QStringLiteral("Cylindrical hole shrink fuse failed");
                return false;
            }
            rawRes = tryUnify(fuse.Shape());
            outHist = fuse.History();
        } else if (!info.isInternalHole && rNew > info.radiusMm) {
            // Grow external boss via coaxial cylinder fuse
            const TopoDS_Shape boss = makeCylSolid(info.axisOrigin, info.axisDir, info.zMinMm, info.zMaxMm, rNew);
            BRepAlgoAPI_Fuse fuse;
            TopTools_ListOfShape args; args.Append(baseShape);
            TopTools_ListOfShape tools; tools.Append(boss);
            fuse.SetArguments(args); fuse.SetTools(tools);
            fuse.SetFuzzyValue(1e-4); fuse.SetNonDestructive(Standard_True);
            fuse.Build();
            if (!fuse.IsDone() || fuse.HasErrors() || fuse.Shape().IsNull()) {
                errOut = QStringLiteral("External cylinder boss grow fuse failed");
                return false;
            }
            rawRes = tryUnify(fuse.Shape());
            outHist = fuse.History();
        } else {
            // Shrink external boss via annular cutter (R_old + 1.0 \ R_new)
            const TopoDS_Shape outerC = makeCylSolid(info.axisOrigin, info.axisDir, z0Cut, z1Cut, info.radiusMm + 1.0);
            const TopoDS_Shape innerC = makeCylSolid(info.axisOrigin, info.axisDir, z0Cut - 0.5, z1Cut + 0.5, rNew);
            BRepAlgoAPI_Cut mkRing(outerC, innerC);
            mkRing.SetFuzzyValue(1e-4);
            mkRing.Build();
            if (!mkRing.IsDone() || mkRing.Shape().IsNull()) {
                errOut = QStringLiteral("Failed to construct boss-shrink annular cutter");
                return false;
            }
            BRepAlgoAPI_Cut cut;
            TopTools_ListOfShape args; args.Append(baseShape);
            TopTools_ListOfShape tools; tools.Append(mkRing.Shape());
            cut.SetArguments(args); cut.SetTools(tools);
            cut.SetFuzzyValue(1e-4); cut.SetNonDestructive(Standard_True);
            cut.Build();
            if (!cut.IsDone() || cut.HasErrors() || cut.Shape().IsNull()) {
                errOut = QStringLiteral("External cylinder boss shrink cut failed");
                return false;
            }
            rawRes = tryUnify(cut.Shape());
            outHist = cut.History();
        }

        if (rawRes.IsNull() || !BRepCheck_Analyzer(rawRes).IsValid() || solidVol(rawRes) <= 1e-6) {
            errOut = QStringLiteral("Cylindrical radial offset produced invalid B-Rep geometry");
            return false;
        }
        outShape = rawRes;
        return true;
    } catch (const Standard_Failure& ex) {
        errOut = QStringLiteral("OCCT cylindrical offset error: %1").arg(ex.GetMessageString());
        return false;
    }
}

} // namespace TubeCAD::Model
