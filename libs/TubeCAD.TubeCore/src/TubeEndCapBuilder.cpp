// libs/TubeCAD.TubeCore/src/TubeEndCapBuilder.cpp
#include <TubeCAD/TubeCore/TubeEndCapBuilder.h>
#include <TubeCAD/TubeCore/TubeSectionProfileBuilder.h>
#include "TubeFabGeomHelpers.h"

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <Geom_Circle.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>

namespace TubeCAD::TubeCore {

namespace {

bool resolveTubeEndFrame(const TubeFrameMember& tube,
                         TubeEndSelect whichEnd,
                         Eigen::Vector3d& outEndCenter,
                         Eigen::Vector3d& outOutwardAxis)
{
    if (tube.kind == TubeMemberKind::CutWeldMember) {
        const Eigen::Vector3d d = tube.cutWeldSpec.endPoint - tube.cutWeldSpec.startPoint;
        if (!d.allFinite() || d.norm() <= 1e-4) return false;
        const Eigen::Vector3d u = d.normalized();
        if (whichEnd == TubeEndSelect::StartEnd) {
            outEndCenter = tube.cutWeldSpec.startPoint;
            outOutwardAxis = -u;
        } else {
            outEndCenter = tube.cutWeldSpec.endPoint;
            outOutwardAxis = u;
        }
        return true;
    }

    const auto& segs = tube.bentValidation.straightSegments;
    if (!segs.empty()) {
        if (whichEnd == TubeEndSelect::StartEnd) {
            outEndCenter = segs.front().pStart;
            outOutwardAxis = -segs.front().dir.normalized();
        } else {
            outEndCenter = segs.back().pEnd;
            outOutwardAxis = segs.back().dir.normalized();
        }
        return outOutwardAxis.allFinite() && outOutwardAxis.norm() > 0.5;
    }

    const auto& pts = tube.bentSpec.piPoints;
    if (pts.size() >= 2) {
        if (whichEnd == TubeEndSelect::StartEnd) {
            const Eigen::Vector3d d = pts[1] - pts[0];
            if (d.norm() <= 1e-4) return false;
            outEndCenter = pts.front();
            outOutwardAxis = -d.normalized();
        } else {
            const Eigen::Vector3d d = pts.back() - pts[pts.size() - 2];
            if (d.norm() <= 1e-4) return false;
            outEndCenter = pts.back();
            outOutwardAxis = d.normalized();
        }
        return true;
    }
    return false;
}

double pointToMemberDistApprox(const Eigen::Vector3d& pt, const TubeFrameMember& other)
{
    auto segDist = [&](const Eigen::Vector3d& a, const Eigen::Vector3d& b) {
        const Eigen::Vector3d ab = b - a;
        const double l2 = ab.squaredNorm();
        const double t = (l2 > 1e-9) ? std::clamp((pt - a).dot(ab) / l2, 0.0, 1.0) : 0.0;
        return (pt - (a + t * ab)).norm();
    };
    if (other.kind == TubeMemberKind::CutWeldMember) {
        return segDist(other.cutWeldSpec.startPoint, other.cutWeldSpec.endPoint);
    }
    double best = 1e9;
    const auto& pts = other.bentSpec.piPoints;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        best = std::min(best, segDist(pts[i - 1], pts[i]));
    }
    return best;
}

bool makeRoundedRectCapFace(
    const Eigen::Vector3d& center,
    const Eigen::Vector3d& u,
    const Eigen::Vector3d& v,
    double w, double h, double rCorner,
    TopoDS_Face& outFace)
{
    constexpr double kPi = 3.14159265358979323846;
    const double hw = 0.5 * w, hh = 0.5 * h;
    const double r = std::clamp(rCorner, 0.0, 0.45 * std::min(w, h));
    auto pt = [&](double x, double y) { return detail::toOcctPnt(center + x * u + y * v); };
    BRepBuilderAPI_MakeWire mw;
    if (r <= 0.15) {
        mw.Add(BRepBuilderAPI_MakeEdge(pt(-hw, -hh), pt(hw, -hh)).Edge());
        mw.Add(BRepBuilderAPI_MakeEdge(pt(hw, -hh), pt(hw, hh)).Edge());
        mw.Add(BRepBuilderAPI_MakeEdge(pt(hw, hh), pt(-hw, hh)).Edge());
        mw.Add(BRepBuilderAPI_MakeEdge(pt(-hw, hh), pt(-hw, -hh)).Edge());
    } else {
        const double cx = hw - r, cy = hh - r;
        const gp_Pnt b0 = pt(-cx, -hh), b1 = pt(cx, -hh), r0 = pt(hw, -cy), r1 = pt(hw, cy);
        const gp_Pnt t0 = pt(cx, hh), t1 = pt(-cx, hh), l0 = pt(-hw, cy), l1 = pt(-hw, -cy);
        auto addArc = [&](double acx, double acy, double aMid, const gp_Pnt& pa, const gp_Pnt& pb) {
            GC_MakeArcOfCircle arc(pa, pt(acx + r * std::cos(aMid), acy + r * std::sin(aMid)), pb);
            if (arc.IsDone()) mw.Add(BRepBuilderAPI_MakeEdge(arc.Value()).Edge());
        };
        if (cx > 1e-4) mw.Add(BRepBuilderAPI_MakeEdge(b0, b1).Edge());
        addArc(cx, -cy, -0.25 * kPi, b1, r0);
        if (cy > 1e-4) mw.Add(BRepBuilderAPI_MakeEdge(r0, r1).Edge());
        addArc(cx, cy, 0.25 * kPi, r1, t0);
        if (cx > 1e-4) mw.Add(BRepBuilderAPI_MakeEdge(t0, t1).Edge());
        addArc(-cx, cy, 0.75 * kPi, t1, l0);
        if (cy > 1e-4) mw.Add(BRepBuilderAPI_MakeEdge(l0, l1).Edge());
        addArc(-cx, -cy, -0.75 * kPi, l1, b0);
    }
    if (!mw.IsDone()) return false;
    BRepBuilderAPI_MakeFace mf(mw.Wire(), Standard_True);
    if (!mf.IsDone() || mf.Face().IsNull()) return false;
    outFace = mf.Face();
    return true;
}

} // namespace

TubeEndSelect TubeEndCapBuilder::detectBestOpenEnd(
    const TubeFrameMember& tube,
    const TubeFrameAssembly& assembly,
    const Eigen::Vector3d* optClickPoint)
{
    Eigen::Vector3d pStart = Eigen::Vector3d::Zero(), axStart = Eigen::Vector3d::UnitX();
    Eigen::Vector3d pFinish = Eigen::Vector3d::Zero(), axFinish = Eigen::Vector3d::UnitX();
    if (!resolveTubeEndFrame(tube, TubeEndSelect::StartEnd, pStart, axStart) ||
        !resolveTubeEndFrame(tube, TubeEndSelect::FinishEnd, pFinish, axFinish)) {
        return TubeEndSelect::StartEnd;
    }
    if (optClickPoint && optClickPoint->allFinite()) {
        return ((pFinish - *optClickPoint).norm() < (pStart - *optClickPoint).norm())
            ? TubeEndSelect::FinishEnd : TubeEndSelect::StartEnd;
    }
    double minStartDist = 1e9, minFinishDist = 1e9;
    for (const auto& other : assembly.members()) {
        if (other.id == tube.id) continue;
        const double thresh = tube.boundingRadiusMm() + other.boundingRadiusMm() + 12.0;
        const double ds = pointToMemberDistApprox(pStart, other) - thresh;
        const double df = pointToMemberDistApprox(pFinish, other) - thresh;
        minStartDist = std::min(minStartDist, ds);
        minFinishDist = std::min(minFinishDist, df);
    }
    // Prefer the end that is MORE open (farther from any intersecting tube / notch)
    if (minStartDist < 0.0 && minFinishDist >= 0.0) return TubeEndSelect::FinishEnd;
    if (minFinishDist < 0.0 && minStartDist >= 0.0) return TubeEndSelect::StartEnd;
    return (minFinishDist > minStartDist + 1.0) ? TubeEndSelect::FinishEnd : TubeEndSelect::StartEnd;
}

TubeEndCapResult TubeEndCapBuilder::buildEndCap(
    const TubeFrameMember& tube,
    const TubeEndCapRequest& req)
{
    TubeEndCapResult res;
    auto fail = [&](const QString& code, const QString& msg) {
        res.success = false;
        res.errorCode = code;
        res.message = msg;
        return res;
    };

    if (!std::isfinite(req.thicknessMm) || req.thicknessMm <= 0.2 || req.thicknessMm > 50.0) {
        return fail(QStringLiteral("ERR_INVALID_CAP_THICKNESS"),
                    QStringLiteral("End cap thickness must be within (0.2, 50.0] mm."));
    }
    if (req.direction == TubeCapDirection::Internal &&
        (!std::isfinite(req.insetDistanceMm) || req.insetDistanceMm < 0.0)) {
        return fail(QStringLiteral("ERR_INVALID_CAP_INSET"),
                    QStringLiteral("Internal cap inset distance must be >= 0.0 mm."));
    }

    Eigen::Vector3d endPt = Eigen::Vector3d::Zero();
    Eigen::Vector3d uOut = Eigen::Vector3d::UnitX();
    if (!resolveTubeEndFrame(tube, req.endSelect, endPt, uOut)) {
        return fail(QStringLiteral("ERR_INVALID_TUBE_END"),
                    QStringLiteral("Could not resolve tube endpoint and axial tangent."));
    }

    const double rOuter = tube.outerRadiusMm();
    const double wall = tube.wallThicknessMm();
    const double rInner = tube.innerRadiusMm();
    if (rOuter <= 1.0 || wall <= 0.1 || rInner <= 0.5) {
        return fail(QStringLiteral("ERR_INVALID_TUBE_SECTION"),
                    QStringLiteral("Tube section radii/wall thickness are invalid."));
    }

    const double setback = req.useThicknessRatio
        ? (std::max(0.0, req.thicknessRatio) * wall)
        : std::max(0.0, req.explicitOffsetMm);

    Eigen::Vector3d startCenter = endPt;
    if (req.direction == TubeCapDirection::Inward) {
        startCenter = endPt - req.thicknessMm * uOut;
    } else if (req.direction == TubeCapDirection::Internal) {
        startCenter = endPt - (req.insetDistanceMm + req.thicknessMm) * uOut;
    }

    // Stage B-4: Flat rounded-rectangle laser DXF cap for Square SHS / Rectangular RHS box tubes
    if (tube.isBoxSection()) {
        Eigen::Vector3d ax, u, v, offset;
        if (!TubeSectionProfileBuilder::computeBoxSectionFrame(tube.cutWeldSpec, ax, u, v, offset)) {
            return fail(QStringLiteral("ERR_INVALID_TUBE_END"), QStringLiteral("Failed to resolve box section frame."));
        }
        const double baseW = (req.direction == TubeCapDirection::Internal)
            ? (TubeSectionProfileBuilder::effectiveWidthMm(tube.cutWeldSpec) - 2.0 * wall)
            : TubeSectionProfileBuilder::effectiveWidthMm(tube.cutWeldSpec);
        const double baseH = (req.direction == TubeCapDirection::Internal)
            ? (TubeSectionProfileBuilder::effectiveHeightMm(tube.cutWeldSpec) - 2.0 * wall)
            : TubeSectionProfileBuilder::effectiveHeightMm(tube.cutWeldSpec);
        const double wCap = baseW - 2.0 * setback;
        const double hCap = baseH - 2.0 * setback;
        if (wCap <= 2.0 || hCap <= 2.0) {
            return fail(QStringLiteral("ERR_CAP_RADIUS_COLLAPSED"), QStringLiteral("Weld offset exceeds box section size."));
        }
        const double rCap = std::max(0.2, TubeSectionProfileBuilder::effectiveOuterCornerRadiusMm(tube.cutWeldSpec) - setback);
        try {
            TopoDS_Face face;
            if (!makeRoundedRectCapFace(startCenter + offset, u, v, wCap, hCap, rCap, face)) {
                return fail(QStringLiteral("ERR_CAP_FACE_FAILED"), QStringLiteral("Failed to build SHS/RHS planar cap face."));
            }
            const Eigen::Vector3d prismVec = req.thicknessMm * uOut;
            BRepPrimAPI_MakePrism mkPrism(face, gp_Vec(prismVec.x(), prismVec.y(), prismVec.z()), Standard_True);
            if (!mkPrism.IsDone() || mkPrism.Shape().IsNull() ||
                BRepCheck_Analyzer(mkPrism.Shape()).IsValid() != Standard_True) {
                return fail(QStringLiteral("ERR_CAP_INVALID_SOLID"), QStringLiteral("SHS/RHS end cap failed BRepCheck."));
            }
            res.success = true;
            res.capShape = mkPrism.Shape();
            res.endCenterWorld = endPt + offset;
            res.outwardAxis = uOut;
            res.capDiameterMm = std::max(wCap, hCap);
            res.message = QStringLiteral("Box End Cap %1\u00D7%2 \u00D7 %3 mm built.")
                .arg(wCap, 0, 'f', 1).arg(hCap, 0, 'f', 1).arg(req.thicknessMm, 0, 'f', 1);
            return res;
        } catch (const Standard_Failure& ex) {
            return fail(QStringLiteral("ERR_OCCT_CAP_FAILURE"), QString::fromLatin1(ex.GetMessageString()));
        }
    }

    const double baseRadius = (req.direction == TubeCapDirection::Internal) ? rInner : rOuter;
    const double rCap = baseRadius - setback;
    if (!std::isfinite(rCap) || rCap <= 1.0) {
        return fail(QStringLiteral("ERR_CAP_RADIUS_COLLAPSED"),
                    QStringLiteral("Weld offset / ratio exceeds available tube radius."));
    }

    try {
        const gp_Ax2 ax2(detail::toOcctPnt(startCenter), detail::toOcctDir(uOut));
        const gp_Circ circ(ax2, rCap);
        const TopoDS_Edge edge = BRepBuilderAPI_MakeEdge(circ).Edge();
        const TopoDS_Wire wire = BRepBuilderAPI_MakeWire(edge).Wire();
        BRepBuilderAPI_MakeFace mkFace(wire, Standard_True);
        if (!mkFace.IsDone()) {
            return fail(QStringLiteral("ERR_CAP_FACE_FAILED"),
                        QStringLiteral("Failed to build planar circular cap face."));
        }

        const Eigen::Vector3d prismVec = req.thicknessMm * uOut;
        BRepPrimAPI_MakePrism mkPrism(
            mkFace.Face(), gp_Vec(prismVec.x(), prismVec.y(), prismVec.z()), Standard_True);
        if (!mkPrism.IsDone()) {
            return fail(QStringLiteral("ERR_CAP_PRISM_FAILED"),
                        QStringLiteral("Failed to extrude planar end cap solid."));
        }

        const TopoDS_Shape shape = mkPrism.Shape();
        if (shape.IsNull() || !TopExp_Explorer(shape, TopAbs_SOLID).More() ||
            BRepCheck_Analyzer(shape).IsValid() != Standard_True) {
            return fail(QStringLiteral("ERR_CAP_INVALID_SOLID"),
                        QStringLiteral("Generated end cap failed BRepCheck validity."));
        }

        res.success = true;
        res.capShape = shape;
        res.endCenterWorld = endPt;
        res.outwardAxis = uOut;
        res.capDiameterMm = 2.0 * rCap;
        res.message = QStringLiteral("End cap Ø%1 × %2 mm built.")
            .arg(res.capDiameterMm, 0, 'f', 2)
            .arg(req.thicknessMm, 0, 'f', 1);
        return res;
    } catch (const Standard_Failure& ex) {
        return fail(QStringLiteral("ERR_OCCT_CAP_FAILURE"),
                    QString::fromLatin1(ex.GetMessageString()));
    }
}

} // namespace TubeCAD::TubeCore
