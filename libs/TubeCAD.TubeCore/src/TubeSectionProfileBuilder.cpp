// libs/TubeCAD.TubeCore/src/TubeSectionProfileBuilder.cpp
#include <TubeCAD/TubeCore/TubeSectionProfileBuilder.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>

#include <Eigen/Geometry>

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <ShapeFix_Shape.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <set>

namespace TubeCAD::TubeCore {

namespace {

constexpr double kPi = 3.14159265358979323846;

gp_Pnt toPnt(const Eigen::Vector3d& p) { return gp_Pnt(p.x(), p.y(), p.z()); }
gp_Dir toDir(const Eigen::Vector3d& d) { return gp_Dir(d.x(), d.y(), d.z()); }
gp_Vec toVec(const Eigen::Vector3d& v) { return gp_Vec(v.x(), v.y(), v.z()); }

// Builds a closed CCW rounded rectangle wire in the plane (origin, u, v, normal=u x v).
bool buildRoundedRectWire(
    const Eigen::Vector3d& origin,
    const Eigen::Vector3d& u,
    const Eigen::Vector3d& v,
    const Eigen::Vector3d& normal,
    double widthMm,
    double heightMm,
    double cornerR,
    TopoDS_Wire& outWire,
    QString& err)
{
    if (widthMm <= 0.5 || heightMm <= 0.5) {
        err = QStringLiteral("Box section width and height must exceed 0.5 mm.");
        return false;
    }
    const double hw = 0.5 * widthMm;
    const double hh = 0.5 * heightMm;
    const double r = std::clamp(cornerR, 0.0, 0.45 * std::min(widthMm, heightMm));
    auto pt = [&](double x, double y) -> gp_Pnt {
        return toPnt(origin + x * u + y * v);
    };

    try {
        BRepBuilderAPI_MakeWire mw;
        if (r <= 0.15) {
            const gp_Pnt p0 = pt(-hw, -hh), p1 = pt(hw, -hh), p2 = pt(hw, hh), p3 = pt(-hw, hh);
            mw.Add(BRepBuilderAPI_MakeEdge(p0, p1).Edge());
            mw.Add(BRepBuilderAPI_MakeEdge(p1, p2).Edge());
            mw.Add(BRepBuilderAPI_MakeEdge(p2, p3).Edge());
            mw.Add(BRepBuilderAPI_MakeEdge(p3, p0).Edge());
        } else {
            const double cx = hw - r;
            const double cy = hh - r;
            // 8 tangent transition points CCW starting bottom-left of bottom edge
            const gp_Pnt b0 = pt(-cx, -hh), b1 = pt(cx, -hh);
            const gp_Pnt r0 = pt(hw, -cy),  r1 = pt(hw, cy);
            const gp_Pnt t0 = pt(cx, hh),   t1 = pt(-cx, hh);
            const gp_Pnt l0 = pt(-hw, cy),  l1 = pt(-hw, -cy);

            auto addArc = [&](double acx, double acy, double aMidRad, const gp_Pnt& pa, const gp_Pnt& pb) {
                const gp_Pnt pm = pt(acx + r * std::cos(aMidRad), acy + r * std::sin(aMidRad));
                GC_MakeArcOfCircle arc(pa, pm, pb);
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
        (void)normal;
        if (!mw.IsDone() || mw.Wire().IsNull()) {
            err = QStringLiteral("Failed to build closed rounded-rectangle section wire.");
            return false;
        }
        outWire = mw.Wire();
        return true;
    } catch (const Standard_Failure& ex) {
        err = QStringLiteral("OCCT section wire error: %1").arg(ex.GetMessageString());
        return false;
    }
}

TopoDS_Shape extractLargestValidSolid(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return TopoDS_Shape();
    TopoDS_Shape best;
    double bestVol = -1.0;
    for (TopExp_Explorer exp(shape, TopAbs_SOLID); exp.More(); exp.Next()) {
        const double v = TubeSolidBuilder::computeSolidVolumeMm3(exp.Current());
        if (v > bestVol) { bestVol = v; best = exp.Current(); }
    }
    if (!best.IsNull() && BRepCheck_Analyzer(best).IsValid() == Standard_True && bestVol > 1e-6) {
        return best;
    }
    try {
        ShapeFix_Shape fixer(shape);
        fixer.SetPrecision(1e-4);
        fixer.SetMaxTolerance(1e-2);
        fixer.Perform();
        for (TopExp_Explorer exp(fixer.Shape(), TopAbs_SOLID); exp.More(); exp.Next()) {
            const double v = TubeSolidBuilder::computeSolidVolumeMm3(exp.Current());
            if (v > 1e-6 && BRepCheck_Analyzer(exp.Current()).IsValid() == Standard_True) return exp.Current();
        }
    } catch (const Standard_Failure&) {}
    return best;
}

// Trims shape by removing all material on the +planeNormal side of (planePoint, planeNormal).
bool cutShapeByHalfSpace(
    const TopoDS_Shape& shape,
    const Eigen::Vector3d& planePoint,
    const Eigen::Vector3d& planeNormalRaw,
    TopoDS_Shape& outTrimmed)
{
    outTrimmed = shape;
    if (shape.IsNull() || planeNormalRaw.norm() < 1e-9) return false;
    const Eigen::Vector3d n = planeNormalRaw.normalized();
    const Eigen::Vector3d ref = (std::abs(n.x()) < 0.9) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
    const Eigen::Vector3d u = n.cross(ref).normalized();
    const Eigen::Vector3d v = n.cross(u).normalized();
    constexpr double kHalf = 2000.0;
    const Eigen::Vector3d boxOrigin = planePoint - kHalf * u - kHalf * v;
    try {
        const gp_Ax2 ax(toPnt(boxOrigin), toDir(n), toDir(u));
        TopoDS_Shape cutter = BRepPrimAPI_MakeBox(ax, 2.0 * kHalf, 2.0 * kHalf, kHalf).Shape();
        BRepAlgoAPI_Cut cut(shape, cutter);
        cut.SetFuzzyValue(1e-3);
        cut.Build();
        if (!cut.IsDone() || cut.Shape().IsNull()) return false;
        const TopoDS_Shape kept = extractLargestValidSolid(cut.Shape());
        if (kept.IsNull() || TubeSolidBuilder::computeSolidVolumeMm3(kept) <= 1.0) return false;
        outTrimmed = kept;
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

} // namespace

double TubeSectionProfileBuilder::effectiveWidthMm(const CutWeldMemberSpec& spec) noexcept
{
    if (spec.sectionProfile == TubeSectionProfile::RoundChs) return spec.outerDiameterMm;
    return (spec.sectionWidthMm > 1.0) ? spec.sectionWidthMm : spec.outerDiameterMm;
}

double TubeSectionProfileBuilder::effectiveHeightMm(const CutWeldMemberSpec& spec) noexcept
{
    if (spec.sectionProfile == TubeSectionProfile::RoundChs) return spec.outerDiameterMm;
    if (spec.sectionProfile == TubeSectionProfile::SquareShs) return effectiveWidthMm(spec);
    return (spec.sectionHeightMm > 1.0) ? spec.sectionHeightMm : effectiveWidthMm(spec);
}

double TubeSectionProfileBuilder::effectiveOuterCornerRadiusMm(const CutWeldMemberSpec& spec) noexcept
{
    const double minSide = std::min(effectiveWidthMm(spec), effectiveHeightMm(spec));
    if (spec.cornerRadiusMm > 0.0) {
        return std::clamp(spec.cornerRadiusMm, 0.2, 0.45 * minSide);
    }
    return std::clamp(2.0 * spec.wallThicknessMm, 0.2, 0.35 * minSide);
}

bool TubeSectionProfileBuilder::computeBoxSectionFrame(
    const CutWeldMemberSpec& spec,
    Eigen::Vector3d& outAxis,
    Eigen::Vector3d& outU,
    Eigen::Vector3d& outV,
    Eigen::Vector3d& outCenterOffset)
{
    const Eigen::Vector3d delta = spec.endPoint - spec.startPoint;
    const double len = delta.norm();
    if (!delta.allFinite() || len < 1e-4) return false;
    outAxis = delta / len;

    Eigen::Vector3d up = spec.refUpHint.allFinite() && spec.refUpHint.norm() > 1e-6
        ? spec.refUpHint.normalized() : Eigen::Vector3d::UnitZ();
    Eigen::Vector3d v0 = up - up.dot(outAxis) * outAxis;
    if (v0.norm() < 1e-5) {
        const Eigen::Vector3d fallback = (std::abs(outAxis.z()) < 0.9)
            ? Eigen::Vector3d::UnitZ() : Eigen::Vector3d::UnitY();
        v0 = fallback - fallback.dot(outAxis) * outAxis;
    }
    v0.normalize();
    Eigen::Vector3d u0 = v0.cross(outAxis).normalized();

    const double rad = (std::isfinite(spec.rotationDeg) ? spec.rotationDeg : 0.0) * (kPi / 180.0);
    const double c = std::cos(rad), s = std::sin(rad);
    outU = (c * u0 + s * v0).normalized();
    outV = (-s * u0 + c * v0).normalized();

    const double w = effectiveWidthMm(spec);
    const double h = effectiveHeightMm(spec);
    outCenterOffset = Eigen::Vector3d::Zero();
    switch (spec.alignment) {
    case ProfileAlignment::Center:      break;
    case ProfileAlignment::TopFlush:    outCenterOffset = -0.5 * h * outV; break;
    case ProfileAlignment::BottomFlush: outCenterOffset =  0.5 * h * outV; break;
    case ProfileAlignment::LeftFlush:   outCenterOffset =  0.5 * w * outU; break;
    case ProfileAlignment::RightFlush:  outCenterOffset = -0.5 * w * outU; break;
    }
    return true;
}

bool TubeSectionProfileBuilder::buildBoxHollowSolid(
    const CutWeldMemberSpec& spec,
    TopoDS_Shape& outShape,
    QString& err,
    Model::FeatureShapeHistory* outHistory)
{
    outShape.Nullify();
    err.clear();
    if (outHistory) outHistory->clear();

    const double w = effectiveWidthMm(spec);
    const double h = effectiveHeightMm(spec);
    const double wt = spec.wallThicknessMm;
    const double len = (spec.endPoint - spec.startPoint).norm();

    if (!std::isfinite(w) || !std::isfinite(h) || !std::isfinite(wt) || !std::isfinite(len) ||
        w < 4.0 || h < 4.0 || wt < 0.4 || 2.0 * wt >= std::min(w, h) - 0.1 || len < 2.0) {
        err = QStringLiteral("Invalid SHS/RHS dimensions (require W,H >= 4mm, 2*wall < min(W,H), L >= 2mm).");
        return false;
    }

    Eigen::Vector3d axis, u, v, offset;
    if (!computeBoxSectionFrame(spec, axis, u, v, offset)) {
        err = QStringLiteral("Degenerate SHS/RHS centerline.");
        return false;
    }

    const double rOut = effectiveOuterCornerRadiusMm(spec);
    const double wIn = w - 2.0 * wt;
    const double hIn = h - 2.0 * wt;
    const double rIn = std::clamp(rOut - wt, 0.2, 0.45 * std::min(wIn, hIn));
    const Eigen::Vector3d startPt = spec.startPoint + offset;

    TopoDS_Wire outerWire, innerWire;
    if (!buildRoundedRectWire(startPt, u, v, axis, w, h, rOut, outerWire, err) ||
        !buildRoundedRectWire(startPt, u, v, axis, wIn, hIn, rIn, innerWire, err)) {
        return false;
    }

    try {
        BRepBuilderAPI_MakeFace mf(outerWire, Standard_True);
        mf.Add(TopoDS::Wire(innerWire.Reversed()));
        mf.Build();
        if (!mf.IsDone() || mf.Face().IsNull()) {
            err = QStringLiteral("OCCT failed to create hollow SHS/RHS section face.");
            return false;
        }
        BRepPrimAPI_MakePrism prism(mf.Face(), toVec(axis * len), Standard_True);
        prism.Build();
        if (!prism.IsDone() || prism.Shape().IsNull()) {
            err = QStringLiteral("OCCT failed to extrude SHS/RHS hollow solid.");
            return false;
        }
        TopoDS_Shape solid = extractLargestValidSolid(prism.Shape());
        if (solid.IsNull()) {
            err = QStringLiteral("SHS/RHS solid failed BRepCheck_Analyzer.");
            return false;
        }
        outShape = solid;
        return true;
    } catch (const Standard_Failure& ex) {
        err = QStringLiteral("OCCT SHS/RHS build error: %1").arg(ex.GetMessageString());
        return false;
    }
}

bool TubeSectionProfileBuilder::buildExtendedBoxCutter(
    const CutWeldMemberSpec& spec,
    double extensionMm,
    double radialToleranceMm,
    TopoDS_Shape& outCutter,
    QString& err)
{
    outCutter.Nullify();
    err.clear();

    Eigen::Vector3d axis, u, v, offset;
    if (!computeBoxSectionFrame(spec, axis, u, v, offset)) {
        err = QStringLiteral("Degenerate SHS/RHS header centerline.");
        return false;
    }
    const double len = (spec.endPoint - spec.startPoint).norm();
    const double ext = std::max(0.0, std::isfinite(extensionMm) ? extensionMm : 0.0);
    const double tol = std::max(0.0, std::isfinite(radialToleranceMm) ? radialToleranceMm : 0.0);
    const double w = effectiveWidthMm(spec) + 2.0 * tol;
    const double h = effectiveHeightMm(spec) + 2.0 * tol;
    const double rOut = effectiveOuterCornerRadiusMm(spec) + tol;
    const Eigen::Vector3d startExt = spec.startPoint + offset - ext * axis;

    TopoDS_Wire outerWire;
    if (!buildRoundedRectWire(startExt, u, v, axis, w, h, rOut, outerWire, err)) {
        return false;
    }
    try {
        BRepBuilderAPI_MakeFace mf(outerWire, Standard_True);
        if (!mf.IsDone() || mf.Face().IsNull()) {
            err = QStringLiteral("Failed to build box cutter profile face.");
            return false;
        }
        BRepPrimAPI_MakePrism prism(mf.Face(), toVec(axis * (len + 2.0 * ext)), Standard_True);
        prism.Build();
        if (!prism.IsDone() || prism.Shape().IsNull()) {
            err = QStringLiteral("Failed to extrude extended box cutter.");
            return false;
        }
        outCutter = extractLargestValidSolid(prism.Shape());
        return !outCutter.IsNull();
    } catch (const Standard_Failure& ex) {
        err = QStringLiteral("OCCT box cutter error: %1").arg(ex.GetMessageString());
        return false;
    }
}

std::vector<StructuralSegmentInput> TubeSectionProfileBuilder::extractSegmentsFromSketch(
    const Model::Sketch& sketch,
    const std::vector<int>& entityIdFilter)
{
    std::vector<StructuralSegmentInput> out;
    std::set<int> filter(entityIdFilter.begin(), entityIdFilter.end());
    const auto& pln = sketch.plane();
    const auto orig = pln.origin();
    const auto xAx = pln.xAxis();
    const auto yAx = pln.yAxis();
    auto to3d = [&](double u, double v) -> Eigen::Vector3d {
        return Eigen::Vector3d(
            orig.x() + u * xAx.x() + v * yAx.x(),
            orig.y() + u * xAx.y() + v * yAx.y(),
            orig.z() + u * xAx.z() + v * yAx.z());
    };

    for (const auto* line : sketch.lines()) {
        if (!line || line->isConstruction()) continue;
        if (!filter.empty() && filter.count(line->id()) == 0) continue;
        const auto* sp = line->startPoint();
        const auto* ep = line->endPoint();
        if (!sp || !ep) continue;
        const Eigen::Vector3d p0 = to3d(sp->x(), sp->y());
        const Eigen::Vector3d p1 = to3d(ep->x(), ep->y());
        if ((p1 - p0).norm() >= 5.0) {
            out.push_back({p0, p1, line->id()});
        }
    }
    return out;
}

bool TubeSectionProfileBuilder::buildStructuralGroup(
    const std::vector<StructuralSegmentInput>& segments,
    const CutWeldMemberSpec& templateSpec,
    StructuralCornerMode cornerMode,
    std::vector<StructuralMemberResult>& outResults,
    QString& err)
{
    outResults.clear();
    err.clear();
    if (segments.empty()) {
        err = QStringLiteral("Sketch Chain contains no valid non-construction line segments.");
        return false;
    }

    const double maxSection = std::max(effectiveWidthMm(templateSpec), effectiveHeightMm(templateSpec));
    const double cornerExt = 0.75 * maxSection;
    constexpr double kJointTol = 0.5;

    struct CornerLink {
        std::size_t idxA = 0;
        bool aUsesStart = false;
        std::size_t idxB = 0;
        bool bUsesStart = false;
        Eigen::Vector3d vertex = Eigen::Vector3d::Zero();
    };
    std::vector<CornerLink> corners;
    std::vector<bool> extStart(segments.size(), false);
    std::vector<bool> extEnd(segments.size(), false);

    for (std::size_t i = 0; i < segments.size(); ++i) {
        for (std::size_t j = i + 1; j < segments.size(); ++j) {
            const Eigen::Vector3d aPts[2] = {segments[i].start, segments[i].end};
            const Eigen::Vector3d bPts[2] = {segments[j].start, segments[j].end};
            for (int ea = 0; ea < 2; ++ea) {
                for (int eb = 0; eb < 2; ++eb) {
                    if ((aPts[ea] - bPts[eb]).norm() <= kJointTol) {
                        corners.push_back({i, ea == 0, j, eb == 0, 0.5 * (aPts[ea] + bPts[eb])});
                        if (ea == 0) extStart[i] = true; else extEnd[i] = true;
                        if (eb == 0) extStart[j] = true; else extEnd[j] = true;
                    }
                }
            }
        }
    }

    // Build each member (extended at shared corners so miter/butt trims are solid)
    outResults.resize(segments.size());
    for (std::size_t i = 0; i < segments.size(); ++i) {
        const Eigen::Vector3d d = segments[i].end - segments[i].start;
        if (d.norm() < 5.0) {
            err = QStringLiteral("Segment #%1 in Sketch Chain is shorter than 5 mm.").arg(static_cast<int>(i + 1));
            return false;
        }
        const Eigen::Vector3d dir = d.normalized();
        CutWeldMemberSpec spec = templateSpec;
        const Eigen::Vector3d extVec = cornerExt * dir;
        spec.startPoint = extStart[i] ? (segments[i].start - extVec) : segments[i].start;
        spec.endPoint = extEnd[i] ? (segments[i].end + extVec) : segments[i].end;
        if (spec.sectionProfile != TubeSectionProfile::RoundChs) {
            spec.outerDiameterMm = std::min(effectiveWidthMm(spec), effectiveHeightMm(spec));
        }

        TopoDS_Shape raw;
        QString buildErr;
        if (!TubeSolidBuilder::buildCutWeldHollowSolid(spec, raw, buildErr) || raw.IsNull()) {
            err = QStringLiteral("Failed building Sketch Chain member #%1: %2")
                .arg(static_cast<int>(i + 1)).arg(buildErr);
            return false;
        }
        // Keep nominal sketch endpoints on spec for accurate cut-list length, trimmedShape holds exact mitered solid
        CutWeldMemberSpec nominalSpec = spec;
        nominalSpec.startPoint = segments[i].start;
        nominalSpec.endPoint = segments[i].end;
        outResults[i] = {nominalSpec, raw, false};
    }

    // Apply Miter or Butt trimming at every shared corner vertex
    for (const auto& c : corners) {
        const Eigen::Vector3d dirA = (c.aUsesStart
            ? (segments[c.idxA].end - segments[c.idxA].start)
            : (segments[c.idxA].start - segments[c.idxA].end)).normalized();
        const Eigen::Vector3d dirB = (c.bUsesStart
            ? (segments[c.idxB].end - segments[c.idxB].start)
            : (segments[c.idxB].start - segments[c.idxB].end)).normalized();
        if (std::abs(dirA.dot(dirB)) > 0.995) continue; // collinear

        if (cornerMode == StructuralCornerMode::Miter) {
            const Eigen::Vector3d cutNormA = (dirB - dirA).normalized(); // points toward B (excess side of A)
            const Eigen::Vector3d cutNormB = -cutNormA;                  // points toward A (excess side of B)
            if (cutShapeByHalfSpace(outResults[c.idxA].trimmedShape, c.vertex, cutNormA, outResults[c.idxA].trimmedShape)) {
                outResults[c.idxA].wasTrimmed = true;
            }
            if (cutShapeByHalfSpace(outResults[c.idxB].trimmedShape, c.vertex, cutNormB, outResults[c.idxB].trimmedShape)) {
                outResults[c.idxB].wasTrimmed = true;
            }
        } else {
            const bool firstWins = (cornerMode == StructuralCornerMode::ButtFirst);
            const std::size_t winIdx = firstWins ? c.idxA : c.idxB;
            const std::size_t loseIdx = firstWins ? c.idxB : c.idxA;
            const Eigen::Vector3d winDir = firstWins ? dirA : dirB;
            const Eigen::Vector3d loseDir = firstWins ? dirB : dirA;
            const double halfWin = 0.5 * maxSection;
            // Trim winner outer end square at vertex + halfWin * (-winDir)
            const Eigen::Vector3d winEndPlanePt = c.vertex - halfWin * winDir;
            if (cutShapeByHalfSpace(outResults[winIdx].trimmedShape, winEndPlanePt, -winDir, outResults[winIdx].trimmedShape)) {
                outResults[winIdx].wasTrimmed = true;
            }
            // Trim loser flush against winner side face
            const Eigen::Vector3d loseCutPt = c.vertex + halfWin * loseDir;
            if (cutShapeByHalfSpace(outResults[loseIdx].trimmedShape, loseCutPt, -loseDir, outResults[loseIdx].trimmedShape)) {
                outResults[loseIdx].wasTrimmed = true;
            }
        }
    }
    return true;
}

} // namespace TubeCAD::TubeCore
