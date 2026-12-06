// libs/TubeCAD.Model/src/Features/LoftGuideAndConnectorOps.cpp
// Layer 2 pure OCCT/Eigen Loft Connectors (Auto-Untwist), Start/End Normal-to-Profile & Guide Curves.
#include <TubeCAD/Model/Features/LoftGuideAndConnectorOps.h>

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchWireBuilder.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepOffsetAPI_MakePipeShell.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_Shape.hxx>
#include <ShapeFix_Shape.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;

double solidVolume(const TopoDS_Shape& s)
{
    if (s.IsNull()) return 0.0;
    GProp_GProps p;
    BRepGProp::VolumeProperties(s, p);
    return std::abs(p.Mass());
}

bool validSolid(TopoDS_Shape& shape)
{
    if (shape.IsNull()) return false;
    auto check = [](const TopoDS_Shape& s) {
        TopExp_Explorer se(s, TopAbs_SOLID);
        return se.More() && BRepCheck_Analyzer(s).IsValid() == Standard_True && solidVolume(s) > 1e-5;
    };
    if (check(shape)) return true;
    ShapeFix_Shape fx(shape);
    fx.SetPrecision(1e-4);
    fx.SetMaxTolerance(1e-2);
    fx.Perform();
    TopoDS_Shape fixed = fx.Shape();
    if (check(fixed)) { shape = fixed; return true; }
    return false;
}

std::vector<Eigen::Vector3d> sampleWireVerticesUniform(const TopoDS_Wire& wire, int numSamples)
{
    std::vector<Eigen::Vector3d> dense;
    for (BRepTools_WireExplorer we(wire); we.More(); we.Next()) {
        const TopoDS_Edge& e = we.Current();
        BRepAdaptor_Curve c(e);
        const double u0 = c.FirstParameter(), u1 = c.LastParameter();
        const bool rev = (e.Orientation() == TopAbs_REVERSED);
        const int segSteps = (c.GetType() == GeomAbs_Line) ? 4 : 24;
        for (int i = 0; i < segSteps; ++i) {
            const double t = static_cast<double>(i) / static_cast<double>(segSteps);
            const double u = rev ? (u1 - t * (u1 - u0)) : (u0 + t * (u1 - u0));
            const gp_Pnt p = c.Value(u);
            dense.emplace_back(p.X(), p.Y(), p.Z());
        }
    }
    if (dense.size() < 3ULL) return dense;
    std::vector<double> cum(dense.size() + 1ULL, 0.0);
    for (size_t i = 0; i < dense.size(); ++i) {
        const auto& a = dense[i];
        const auto& b = dense[(i + 1ULL) % dense.size()];
        cum[i + 1ULL] = cum[i] + (b - a).norm();
    }
    const double totalLen = cum.back();
    if (totalLen <= 1e-6) return dense;

    std::vector<Eigen::Vector3d> out;
    out.reserve(static_cast<size_t>(numSamples));
    for (int k = 0; k < numSamples; ++k) {
        const double target = totalLen * (static_cast<double>(k) / static_cast<double>(numSamples));
        auto it = std::upper_bound(cum.begin(), cum.end(), target);
        size_t idx = (it == cum.begin()) ? 0ULL : static_cast<size_t>((it - cum.begin()) - 1);
        if (idx >= dense.size()) idx = dense.size() - 1ULL;
        const double segL = cum[idx + 1ULL] - cum[idx];
        const double f = (segL > 1e-9) ? std::clamp((target - cum[idx]) / segL, 0.0, 1.0) : 0.0;
        const auto& a = dense[idx];
        const auto& b = dense[(idx + 1ULL) % dense.size()];
        out.push_back((1.0 - f) * a + f * b);
    }
    return out;
}

TopoDS_Wire wireFromClosedPoints3D(const std::vector<Eigen::Vector3d>& pts)
{
    if (pts.size() < 3ULL) return TopoDS_Wire();
    BRepBuilderAPI_MakeWire mw;
    for (size_t i = 0; i < pts.size(); ++i) {
        const auto& a = pts[i];
        const auto& b = pts[(i + 1ULL) % pts.size()];
        if ((b - a).norm() <= 1e-6) continue;
        BRepBuilderAPI_MakeEdge me(gp_Pnt(a.x(), a.y(), a.z()), gp_Pnt(b.x(), b.y(), b.z()));
        if (me.IsDone()) mw.Add(me.Edge());
    }
    return mw.IsDone() ? mw.Wire() : TopoDS_Wire();
}

Eigen::Vector3d centroidOf(const std::vector<Eigen::Vector3d>& pts)
{
    Eigen::Vector3d c = Eigen::Vector3d::Zero();
    for (const auto& p : pts) c += p;
    return pts.empty() ? c : (c / static_cast<double>(pts.size()));
}

Eigen::Vector3d wirePolygonNormal(const std::vector<Eigen::Vector3d>& pts)
{
    const Eigen::Vector3d c = centroidOf(pts);
    Eigen::Vector3d acc = Eigen::Vector3d::Zero();
    for (size_t i = 0; i < pts.size(); ++i) {
        acc += (pts[i] - c).cross(pts[(i + 1ULL) % pts.size()] - c);
    }
    return (acc.norm() > 1e-9) ? acc.normalized() : Eigen::Vector3d::UnitZ();
}

std::vector<Eigen::Vector3d> sampleOpenGuide3D(const Sketch& guideSk, int count)
{
    const TopoDS_Wire w = SketchWireBuilder::buildRawWire(guideSk);
    std::vector<Eigen::Vector3d> raw;
    if (w.IsNull()) return raw;
    for (BRepTools_WireExplorer we(w); we.More(); we.Next()) {
        const TopoDS_Edge& e = we.Current();
        BRepAdaptor_Curve c(e);
        const double u0 = c.FirstParameter(), u1 = c.LastParameter();
        const bool rev = (e.Orientation() == TopAbs_REVERSED);
        const int steps = std::max(8, count);
        for (int i = 0; i <= steps; ++i) {
            const double t = static_cast<double>(i) / static_cast<double>(steps);
            const double u = rev ? (u1 - t * (u1 - u0)) : (u0 + t * (u1 - u0));
            const gp_Pnt p = c.Value(u);
            const Eigen::Vector3d v(p.X(), p.Y(), p.Z());
            if (raw.empty() || (v - raw.back()).norm() > 1e-4) raw.push_back(v);
        }
    }
    return raw;
}

Eigen::Vector3d evalGuideAtZFraction(
    const std::vector<Eigen::Vector3d>& guidePts,
    const Eigen::Vector3d& startC,
    const Eigen::Vector3d& endC,
    double t01)
{
    if (guidePts.empty()) return (1.0 - t01) * startC + t01 * endC;
    const Eigen::Vector3d axis = endC - startC;
    const double axisSq = std::max(1e-6, axis.squaredNorm());
    double bestDiff = 1e18;
    Eigen::Vector3d best = guidePts.front();
    for (size_t i = 0; i + 1ULL < guidePts.size(); ++i) {
        const double f0 = (guidePts[i] - startC).dot(axis) / axisSq;
        const double f1 = (guidePts[i + 1ULL] - startC).dot(axis) / axisSq;
        if ((f0 <= t01 && t01 <= f1) || (f1 <= t01 && t01 <= f0)) {
            const double denom = f1 - f0;
            const double alpha = (std::abs(denom) > 1e-8) ? std::clamp((t01 - f0) / denom, 0.0, 1.0) : 0.0;
            return (1.0 - alpha) * guidePts[i] + alpha * guidePts[i + 1ULL];
        }
        const double d = std::abs(f0 - t01);
        if (d < bestDiff) { bestDiff = d; best = guidePts[i]; }
    }
    return best;
}

} // namespace

TopoDS_Wire LoftGuideAndConnectorOps::alignAndShiftClosedWire(
    const TopoDS_Wire& rawWire,
    const Geometry::Plane& sectionPlane,
    const Eigen::Vector3d& targetAnchorDir,
    const Eigen::Vector3d& targetLoftForwardDir,
    double phaseOffset01,
    Eigen::Vector3d* outConnectorPt3D)
{
    if (rawWire.IsNull()) return TopoDS_Wire();

    // Extract raw edges in wire order
    std::vector<TopoDS_Edge> edges;
    for (BRepTools_WireExplorer we(rawWire); we.More(); we.Next()) {
        edges.push_back(we.Current());
    }
    if (edges.empty()) return rawWire;

    // Single-edge circle/closed curve or polygonal wire: check if phase shift or untwist is needed
    auto verts = sampleWireVerticesUniform(rawWire, 48);
    if (verts.size() < 3ULL) return rawWire;
    const Eigen::Vector3d c = centroidOf(verts);
    Eigen::Vector3d wNorm = wirePolygonNormal(verts);
    const bool flipWinding = (wNorm.dot(targetLoftForwardDir) < 0.0);
    if (flipWinding) std::reverse(verts.begin(), verts.end());

    // Find vertex whose direction from centroid best aligns with targetAnchorDir
    const Eigen::Vector3d plN = Eigen::Vector3d(
        sectionPlane.normal().x(), sectionPlane.normal().y(), sectionPlane.normal().z()).normalized();
    Eigen::Vector3d projAnchor = targetAnchorDir - plN * targetAnchorDir.dot(plN);
    if (projAnchor.norm() < 1e-6) {
        projAnchor = Eigen::Vector3d(sectionPlane.xAxis().x(), sectionPlane.xAxis().y(), sectionPlane.xAxis().z()).normalized();
    } else {
        projAnchor.normalize();
    }

    size_t bestIdx = 0;
    double bestDot = -2.0;
    for (size_t i = 0; i < verts.size(); ++i) {
        const Eigen::Vector3d v = verts[i] - c;
        if (v.norm() <= 1e-6) continue;
        const double d = v.normalized().dot(projAnchor);
        if (d > bestDot) { bestDot = d; bestIdx = i; }
    }

    // Apply user connector phase shift [0, 1)
    double wrappedPhase = phaseOffset01 - std::floor(phaseOffset01);
    const size_t shiftSteps = static_cast<size_t>(std::llround(wrappedPhase * static_cast<double>(verts.size()))) % verts.size();
    const size_t startIdx = (bestIdx + shiftSteps) % verts.size();
    std::rotate(verts.begin(), verts.begin() + static_cast<ptrdiff_t>(startIdx), verts.end());

    if (outConnectorPt3D) *outConnectorPt3D = verts.front();

    // If polygonal with >= 3 distinct edges AND zero user phase offset, preserve exact sharp corners rotated to closest corner!
    if (edges.size() >= 3ULL && std::abs(wrappedPhase) < 1e-5) {
        std::vector<TopoDS_Edge> ordered = edges;
        if (flipWinding) {
            std::reverse(ordered.begin(), ordered.end());
            for (auto& e : ordered) e.Reverse();
        }
        size_t bestEdge = 0;
        double bestCornerDot = -2.0;
        for (size_t i = 0; i < ordered.size(); ++i) {
            BRepAdaptor_Curve ac(ordered[i]);
            const double u = (ordered[i].Orientation() == TopAbs_REVERSED) ? ac.LastParameter() : ac.FirstParameter();
            const gp_Pnt p = ac.Value(u);
            const Eigen::Vector3d v(p.X() - c.x(), p.Y() - c.y(), p.Z() - c.z());
            if (v.norm() > 1e-6) {
                const double d = v.normalized().dot(projAnchor);
                if (d > bestCornerDot) { bestCornerDot = d; bestEdge = i; }
            }
        }
        std::rotate(ordered.begin(), ordered.begin() + static_cast<ptrdiff_t>(bestEdge), ordered.end());
        BRepBuilderAPI_MakeWire mw;
        for (const auto& e : ordered) mw.Add(e);
        if (mw.IsDone()) {
            BRepAdaptor_Curve ac(ordered.front());
            const double u = (ordered.front().Orientation() == TopAbs_REVERSED) ? ac.LastParameter() : ac.FirstParameter();
            const gp_Pnt p = ac.Value(u);
            if (outConnectorPt3D) *outConnectorPt3D = {p.X(), p.Y(), p.Z()};
            return mw.Wire();
        }
    }

    // For smooth circles or arbitrary user phase shift, emit uniform aligned wire
    TopoDS_Wire res = wireFromClosedPoints3D(verts);
    return res.IsNull() ? rawWire : res;
}

TopoDS_Shape LoftGuideAndConnectorOps::buildEnhancedLoftSolid(
    const std::vector<Sketch*>& sections,
    const std::vector<double>& connectorPhaseOffsets,
    LoftEndConstraint startConstraint,
    LoftEndConstraint endConstraint,
    const std::vector<Sketch*>& guideSketches,
    bool ruled,
    std::vector<Eigen::Vector3d>* outConnectorPts3D,
    QString* errorOut)
{
    if (sections.size() < 2ULL) {
        if (errorOut) *errorOut = QStringLiteral("Loft requires at least 2 sections.");
        return TopoDS_Shape();
    }

    // Extract raw outer wires and centroids
    std::vector<TopoDS_Wire> rawWires;
    std::vector<Eigen::Vector3d> centroids;
    for (Sketch* sk : sections) {
        if (!sk) return TopoDS_Shape();
        const TopoDS_Face f = sk->toFace();
        const TopoDS_Wire w = f.IsNull() ? sk->toWire() : BRepTools::OuterWire(f);
        if (w.IsNull()) {
            if (errorOut) *errorOut = QStringLiteral("Failed to extract outer wire from loft section.");
            return TopoDS_Shape();
        }
        rawWires.push_back(w);
        const auto pts = sampleWireVerticesUniform(w, 24);
        centroids.push_back(centroidOf(pts));
    }

    Eigen::Vector3d forward = centroids.back() - centroids.front();
    const double totalSpan = forward.norm();
    if (totalSpan <= 1e-4) {
        forward = Eigen::Vector3d(sections[0]->plane().normal().x(), sections[0]->plane().normal().y(), sections[0]->plane().normal().z());
    }
    forward.normalize();

    // Anchor direction from section 0 X-axis so all subsequent sections align smoothly (zero twist!)
    const auto x0 = sections.front()->plane().xAxis();
    const Eigen::Vector3d anchorDir = Eigen::Vector3d(x0.x(), x0.y(), x0.z()).normalized();

    const bool hasCustomPhase = std::any_of(connectorPhaseOffsets.begin(), connectorPhaseOffsets.end(),
                                            [](double p) { return std::abs(p) > 1e-5; });
    const bool hasGuides = !guideSketches.empty();
    const bool hasNormalEnds = (startConstraint == LoftEndConstraint::NormalToProfile) ||
                               (endConstraint == LoftEndConstraint::NormalToProfile);

    // Align all section wires and record 3D connector points
    std::vector<TopoDS_Wire> alignedWires;
    alignedWires.reserve(rawWires.size());
    if (outConnectorPts3D) outConnectorPts3D->clear();

    for (size_t i = 0; i < rawWires.size(); ++i) {
        const double phase = (i < connectorPhaseOffsets.size()) ? connectorPhaseOffsets[i] : 0.0;
        Eigen::Vector3d connPt = centroids[i];
        TopoDS_Wire aw = alignAndShiftClosedWire(rawWires[i], sections[i]->plane(), anchorDir, forward, phase, &connPt);
        alignedWires.push_back(aw);
        if (outConnectorPts3D) outConnectorPts3D->push_back(connPt);
    }

    // Case 1: Guide Curves present (2 sections + 1 or 2+ guide rails -> guide-fitted intermediate sections!)
    if (hasGuides && sections.size() == 2ULL) {
        std::vector<std::vector<Eigen::Vector3d>> guideCurves;
        for (Sketch* gs : guideSketches) {
            if (!gs) continue;
            auto gp = sampleOpenGuide3D(*gs, 24);
            if (gp.size() >= 2ULL) guideCurves.push_back(std::move(gp));
        }
        if (!guideCurves.empty()) {
            const auto pts0 = sampleWireVerticesUniform(alignedWires[0], 48);
            const auto pts1 = sampleWireVerticesUniform(alignedWires[1], 48);
            if (pts0.size() == 48ULL && pts1.size() == 48ULL) {
                BRepOffsetAPI_ThruSections loft(Standard_True, Standard_False, 1e-4);
                loft.CheckCompatibility(Standard_True);
                loft.SetSmoothing(Standard_True);
                loft.AddWire(alignedWires[0]);

                const double stations[] = {0.20, 0.40, 0.50, 0.60, 0.80};
                for (double t : stations) {
                    std::vector<Eigen::Vector3d> midPts(48);
                    for (size_t k = 0; k < 48ULL; ++k) midPts[k] = (1.0 - t) * pts0[k] + t * pts1[k];
                    const Eigen::Vector3d midC = centroidOf(midPts);

                    // Measure linear interpolation radius & guide target radial envelope
                    double avgR = 0.0;
                    for (const auto& p : midPts) avgR += (p - midC).norm();
                    avgR = std::max(1e-3, avgR / 48.0);

                    if (guideCurves.size() == 1ULL) {
                        const Eigen::Vector3d gPt = evalGuideAtZFraction(guideCurves[0], centroids[0], centroids[1], t);
                        const Eigen::Vector3d linG = (1.0 - t) * evalGuideAtZFraction(guideCurves[0], centroids[0], centroids[1], 0.0)
                                                   + t * evalGuideAtZFraction(guideCurves[0], centroids[0], centroids[1], 1.0);
                        const Eigen::Vector3d delta = gPt - linG;
                        // Apply smooth radial/lateral pull toward the guide curve
                        const Eigen::Vector3d radDir = (gPt - midC);
                        const double gDist = radDir.norm();
                        const double scale = (gDist > 1e-3 && avgR > 1e-3) ? std::clamp(gDist / avgR, 0.25, 4.0) : 1.0;
                        for (auto& p : midPts) {
                            const Eigen::Vector3d rel = p - midC;
                            p = midC + delta * 0.35 + rel * scale;
                        }
                    } else {
                        // Multi-rail: fit center and average radial scale across all rails
                        Eigen::Vector3d railCentroid = Eigen::Vector3d::Zero();
                        double railRadius = 0.0;
                        std::vector<Eigen::Vector3d> gPts;
                        for (const auto& gc : guideCurves) {
                            gPts.push_back(evalGuideAtZFraction(gc, centroids[0], centroids[1], t));
                            railCentroid += gPts.back();
                        }
                        railCentroid /= static_cast<double>(gPts.size());
                        for (const auto& gp : gPts) railRadius += (gp - railCentroid).norm();
                        railRadius = std::max(1e-3, railRadius / static_cast<double>(gPts.size()));
                        const double scale = std::clamp(railRadius / avgR, 0.25, 4.0);
                        for (auto& p : midPts) p = railCentroid + (p - midC) * scale;
                    }
                    TopoDS_Wire mw = wireFromClosedPoints3D(midPts);
                    if (!mw.IsNull()) loft.AddWire(mw);
                }

                loft.AddWire(alignedWires[1]);
                loft.Build();
                if (loft.IsDone() && !loft.Shape().IsNull()) {
                    TopoDS_Shape cand = loft.Shape();
                    if (validSolid(cand)) return cand;
                }
            }
        }
    }

    // Case 2: Standard / Auto-Untwisted / Normal-to-Profile Loft
    try {
        BRepOffsetAPI_ThruSections loft(Standard_True, (ruled && !hasNormalEnds) ? Standard_True : Standard_False, 1e-4);
        loft.CheckCompatibility(Standard_True);
        if (hasNormalEnds || !ruled) {
            loft.SetSmoothing(Standard_True);
            loft.SetContinuity(GeomAbs_C2);
        }

        const double auxStep = std::clamp(totalSpan * 0.04, 0.5, 2.0);
        const auto& wiresToUse = (hasCustomPhase || hasNormalEnds || rawWires.size() >= 2ULL) ? alignedWires : rawWires;

        for (size_t i = 0; i < wiresToUse.size(); ++i) {
            if (i == wiresToUse.size() - 1ULL && endConstraint == LoftEndConstraint::NormalToProfile) {
                Eigen::Vector3d nEnd(sections.back()->plane().normal().x(),
                                     sections.back()->plane().normal().y(),
                                     sections.back()->plane().normal().z());
                nEnd.normalize();
                if (nEnd.dot(forward) < 0.0) nEnd = -nEnd;
                gp_Trsf tr;
                tr.SetTranslation(gp_Vec(-nEnd.x() * auxStep, -nEnd.y() * auxStep, -nEnd.z() * auxStep));
                loft.AddWire(TopoDS::Wire(BRepBuilderAPI_Transform(wiresToUse[i], tr, Standard_True).Shape()));
            }

            loft.AddWire(wiresToUse[i]);

            if (i == 0ULL && startConstraint == LoftEndConstraint::NormalToProfile) {
                Eigen::Vector3d nStart(sections.front()->plane().normal().x(),
                                       sections.front()->plane().normal().y(),
                                       sections.front()->plane().normal().z());
                nStart.normalize();
                if (nStart.dot(forward) < 0.0) nStart = -nStart;
                gp_Trsf tr;
                tr.SetTranslation(gp_Vec(nStart.x() * auxStep, nStart.y() * auxStep, nStart.z() * auxStep));
                loft.AddWire(TopoDS::Wire(BRepBuilderAPI_Transform(wiresToUse[i], tr, Standard_True).Shape()));
            }
        }

        loft.Build();
        if (loft.IsDone() && !loft.Shape().IsNull()) {
            TopoDS_Shape cand = loft.Shape();
            if (validSolid(cand)) return cand;
        }
    } catch (const Standard_Failure& e) {
        if (errorOut) *errorOut = QStringLiteral("OCCT enhanced loft error: %1").arg(e.GetMessageString());
    }

    if (errorOut && errorOut->isEmpty()) {
        *errorOut = QStringLiteral("Enhanced Loft could not generate a valid manifold solid.");
    }
    return TopoDS_Shape();
}

} // namespace TubeCAD::Model
