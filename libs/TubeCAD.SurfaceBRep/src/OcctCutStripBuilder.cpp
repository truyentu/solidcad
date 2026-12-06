// libs/TubeCAD.SurfaceBRep/src/OcctCutStripBuilder.cpp
// Layer 2 headless 2D cut-strip builder (Round/Miter joins, T-junction 2D fuse),
// 3D prism / sheet extrusion, and redundant edge knot simplification.

#include "OcctCutStripBuilder.h"

#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepOffsetAPI_MakeOffset.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GeomAbs_JoinType.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <ShapeFix_Face.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::SurfaceBRep::Detail {

namespace {

constexpr double kPi = 3.14159265358979323846;

gp_Pnt xyPnt(const Eigen::Vector2d& p) noexcept
{
    return gp_Pnt(p.x(), p.y(), 0.0);
}

double signedPolygonArea2D(const std::vector<Eigen::Vector2d>& pts) noexcept
{
    const size_t n = pts.size();
    if (n < 3ULL) return 0.0;
    double area2 = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const auto& a = pts[i];
        const auto& b = pts[(i + 1ULL) % n];
        area2 += a.x() * b.y() - b.x() * a.y();
    }
    return 0.5 * area2;
}

bool makeValidPlanarFaceXY(const TopoDS_Wire& outerWire, TopoDS_Face& outFace)
{
    try {
        const gp_Pln xyPlane(gp::XOY());
        BRepBuilderAPI_MakeFace fm(xyPlane, outerWire, Standard_True);
        if (!fm.IsDone()) return false;
        TopoDS_Face face = fm.Face();
        if (BRepCheck_Analyzer(face).IsValid() != Standard_True) {
            ShapeFix_Face fixer(face);
            fixer.Perform();
            face = fixer.Face();
        }
        if (face.IsNull() || BRepCheck_Analyzer(face).IsValid() != Standard_True) {
            return false;
        }
        outFace = face;
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool buildSegmentStripFaceXY(const Eigen::Vector2d& aIn,
                             const Eigen::Vector2d& bIn,
                             double halfW,
                             bool startFlat,
                             bool endFlat,
                             CornerJoinStyle joinStyle,
                             TopoDS_Face& outFace)
{
    Eigen::Vector2d a = aIn;
    Eigen::Vector2d b = bIn;
    const Eigen::Vector2d ab = b - a;
    const double len = ab.norm();
    if (len < 1e-4) return false;
    const Eigen::Vector2d t = ab / len;
    const Eigen::Vector2d n(-t.y(), t.x()); // Left unit normal

    const Eigen::Vector2d r0 = a - halfW * n;
    const Eigen::Vector2d r1 = b - halfW * n;
    const Eigen::Vector2d l1 = b + halfW * n;
    const Eigen::Vector2d l0 = a + halfW * n;

    try {
        BRepBuilderAPI_MakeWire wm;
        // 1. Right wall: r0 -> r1
        wm.Add(BRepBuilderAPI_MakeEdge(xyPnt(r0), xyPnt(r1)).Edge());

        // 2. End cap at b: r1 -> l1 (CCW)
        if (endFlat || joinStyle == CornerJoinStyle::Miter) {
            wm.Add(BRepBuilderAPI_MakeEdge(xyPnt(r1), xyPnt(l1)).Edge());
        } else {
            const Eigen::Vector2d mid = b + halfW * t;
            GC_MakeArcOfCircle arc(xyPnt(r1), xyPnt(mid), xyPnt(l1));
            if (!arc.IsDone()) return false;
            wm.Add(BRepBuilderAPI_MakeEdge(arc.Value()).Edge());
        }

        // 3. Left wall: l1 -> l0
        wm.Add(BRepBuilderAPI_MakeEdge(xyPnt(l1), xyPnt(l0)).Edge());

        // 4. Start cap at a: l0 -> r0 (CCW)
        if (startFlat || joinStyle == CornerJoinStyle::Miter) {
            wm.Add(BRepBuilderAPI_MakeEdge(xyPnt(l0), xyPnt(r0)).Edge());
        } else {
            const Eigen::Vector2d mid = a - halfW * t;
            GC_MakeArcOfCircle arc(xyPnt(l0), xyPnt(mid), xyPnt(r0));
            if (!arc.IsDone()) return false;
            wm.Add(BRepBuilderAPI_MakeEdge(arc.Value()).Edge());
        }

        if (!wm.IsDone()) return false;
        return makeValidPlanarFaceXY(wm.Wire(), outFace);
    } catch (const Standard_Failure&) {
        return false;
    }
}

void recessPolylineEndpointByArcLength(std::vector<Eigen::Vector2d>& pts,
                                       bool fromStart,
                                       double recessLen)
{
    if (pts.size() < 2ULL || recessLen <= 1e-6) return;
    if (!fromStart) std::reverse(pts.begin(), pts.end());

    double totalLen = 0.0;
    for (size_t i = 0; i + 1ULL < pts.size(); ++i) {
        totalLen += (pts[i + 1ULL] - pts[i]).norm();
    }
    if (totalLen > recessLen * 2.0) {
        double rem = recessLen;
        size_t idx = 0;
        while (idx + 1ULL < pts.size()) {
            const Eigen::Vector2d d = pts[idx + 1ULL] - pts[idx];
            const double segLen = d.norm();
            if (segLen > rem + 1e-6) {
                pts[idx] = pts[idx] + (rem / segLen) * d;
                if (idx > 0ULL) {
                    pts.erase(pts.begin(), pts.begin() + static_cast<std::ptrdiff_t>(idx));
                }
                break;
            }
            rem -= segLen;
            idx++;
        }
    }

    if (!fromStart) std::reverse(pts.begin(), pts.end());
}

bool buildSingleCurveStripFaceXY(const SketchCurve2D& curve,
                                 double halfW,
                                 bool startSnapped,
                                 bool endSnapped,
                                 CornerJoinStyle joinStyle,
                                 TopoDS_Shape& outFaceShape)
{
    if (!curve.closed && curve.points.size() == 2ULL) {
        TopoDS_Face face;
        if (!buildSegmentStripFaceXY(curve.points[0], curve.points[1], halfW,
                                     startSnapped, endSnapped, joinStyle, face)) {
            return false;
        }
        outFaceShape = face;
        return true;
    }

    // Keep un-recessed copy for fallback segment-capsule builder (which uses flat caps at snapped ends).
    std::vector<Eigen::Vector2d> origPts = curve.points;
    if (curve.closed && signedPolygonArea2D(origPts) < 0.0) {
        std::reverse(origPts.begin(), origPts.end());
    }

    // For open multi-segment curves with T-snapped endpoints, recess snapped ends by 0.5*halfW along
    // cumulative arc length so BRepOffsetAPI_MakeOffset's round cap sits strictly inside the crossbar strip.
    std::vector<Eigen::Vector2d> pts = origPts;
    if (!curve.closed && pts.size() >= 2ULL) {
        if (startSnapped) recessPolylineEndpointByArcLength(pts, true, 0.5 * halfW);
        if (endSnapped) recessPolylineEndpointByArcLength(pts, false, 0.5 * halfW);
    }

    TopoDS_Wire wireXY;
    if (!buildWireXYFromPolyline(pts, curve.closed, wireXY)) {
        return false;
    }

    const GeomAbs_JoinType occtJoin = (joinStyle == CornerJoinStyle::Round)
        ? GeomAbs_Arc
        : GeomAbs_Intersection;

    try {
        if (!curve.closed) {
            BRepOffsetAPI_MakeOffset offsetter(wireXY, occtJoin, Standard_False);
            offsetter.Perform(halfW);
            if (offsetter.IsDone() && !offsetter.Shape().IsNull()) {
                for (TopExp_Explorer wExp(offsetter.Shape(), TopAbs_WIRE); wExp.More(); wExp.Next()) {
                    TopoDS_Face face;
                    if (makeValidPlanarFaceXY(TopoDS::Wire(wExp.Current()), face)) {
                        outFaceShape = face;
                        return true;
                    }
                }
            }
        } else {
            BRepOffsetAPI_MakeOffset outerOff(wireXY, occtJoin, Standard_False);
            outerOff.Perform(halfW);
            BRepOffsetAPI_MakeOffset innerOff(wireXY, occtJoin, Standard_False);
            innerOff.Perform(-halfW);
            if (outerOff.IsDone() && innerOff.IsDone()) {
                TopExp_Explorer ow(outerOff.Shape(), TopAbs_WIRE);
                TopExp_Explorer iw(innerOff.Shape(), TopAbs_WIRE);
                if (ow.More() && iw.More()) {
                    const gp_Pln xyPlane(gp::XOY());
                    BRepBuilderAPI_MakeFace fm(xyPlane, TopoDS::Wire(ow.Current()), Standard_True);
                    fm.Add(TopoDS::Wire(iw.Current().Reversed()));
                    if (fm.IsDone()) {
                        TopoDS_Face face = fm.Face();
                        ShapeFix_Face fixer(face);
                        fixer.Perform();
                        face = fixer.Face();
                        if (BRepCheck_Analyzer(face).IsValid() == Standard_True) {
                            outFaceShape = face;
                            return true;
                        }
                    }
                }
            }
        }
    } catch (const Standard_Failure&) {
        // Fall through to segment capsule fusion
    }

    // Robust fallback: fuse individual segment capsules in XY using un-recessed origPts
    const size_t n = origPts.size();
    const size_t segs = curve.closed ? n : (n - 1ULL);
    TopoDS_Shape acc;
    for (size_t i = 0; i < segs; ++i) {
        const bool isStart = (!curve.closed && i == 0ULL && startSnapped);
        const bool isEnd = (!curve.closed && i + 1ULL == segs && endSnapped);
        TopoDS_Face segFace;
        if (!buildSegmentStripFaceXY(origPts[i], origPts[(i + 1ULL) % n], halfW,
                                     isStart, isEnd, joinStyle, segFace)) {
            continue;
        }
        if (acc.IsNull()) {
            acc = segFace;
        } else {
            try {
                BRepAlgoAPI_Fuse fuser(acc, segFace);
                fuser.SetNonDestructive(Standard_True);
                fuser.SetFuzzyValue(1e-4);
                fuser.Build();
                if (fuser.IsDone() && !fuser.Shape().IsNull()) {
                    acc = fuser.Shape();
                }
            } catch (const Standard_Failure&) {
                return false;
            }
        }
    }
    if (acc.IsNull()) return false;
    outFaceShape = acc;
    return true;
}

TopoDS_Shape extrudeLocalShapeToWorld(const TopoDS_Shape& shapeXY,
                                      const ProjectionPlaneFrame& plane,
                                      const Eigen::Vector3d& projDir,
                                      double wStart,
                                      double wEnd)
{
    if (shapeXY.IsNull() || wEnd <= wStart + 1e-6) return TopoDS_Shape();
    const gp_Trsf localToWorld = makeLocalToWorldTrsf(plane);
    gp_Trsf shift;
    shift.SetTranslation(gp_Vec(wStart * projDir.x(), wStart * projDir.y(), wStart * projDir.z()));
    const gp_Trsf totalTrsf = shift * localToWorld;

    BRepBuilderAPI_Transform xform(shapeXY, totalTrsf, Standard_True);
    if (!xform.IsDone()) return TopoDS_Shape();

    const double span = wEnd - wStart;
    BRepPrimAPI_MakePrism prism(xform.Shape(),
                                gp_Vec(span * projDir.x(), span * projDir.y(), span * projDir.z()),
                                Standard_True);
    prism.Build();
    if (!prism.IsDone() || prism.Shape().IsNull()) return TopoDS_Shape();
    return prism.Shape();
}

} // namespace

bool buildClosedLoopsPrism(const std::vector<SketchCurve2D>& curves,
                           const ProjectionPlaneFrame& plane,
                           const Eigen::Vector3d& projDir,
                           double wStart,
                           double wEnd,
                           TopoDS_Shape& outPrism,
                           std::string& outError)
{
    try {
        BRep_Builder builder;
        TopoDS_Compound comp;
        builder.MakeCompound(comp);
        int count = 0;

        for (const auto& c : curves) {
            if (!c.closed || c.points.size() < 3ULL) continue;
            std::vector<Eigen::Vector2d> pts = c.points;
            if (signedPolygonArea2D(pts) < 0.0) {
                std::reverse(pts.begin(), pts.end());
            }
            TopoDS_Wire wireXY;
            if (!buildWireXYFromPolyline(pts, true, wireXY)) {
                outError = "Failed to build closed 2D trim wire.";
                return false;
            }
            TopoDS_Face faceXY;
            if (!makeValidPlanarFaceXY(wireXY, faceXY)) {
                outError = "Failed to build valid planar face for closed trim loop.";
                return false;
            }
            TopoDS_Shape prism = extrudeLocalShapeToWorld(faceXY, plane, projDir, wStart, wEnd);
            if (prism.IsNull() || BRepCheck_Analyzer(prism).IsValid() != Standard_True) {
                outError = "Extruded closed-loop trim prism failed BRepCheck.";
                return false;
            }
            if (count == 0) outPrism = prism;
            builder.Add(comp, prism);
            count++;
        }

        if (count == 0) {
            outError = "No valid closed trim loops supplied.";
            return false;
        }
        if (count > 1) outPrism = comp;
        return true;
    } catch (const Standard_Failure& ex) {
        outError = std::string("OCCT closed-loop prism failure: ") +
                   (ex.GetMessageString() ? ex.GetMessageString() : "unknown");
        return false;
    }
}

bool buildOpenCurvesCuttingSheet(const std::vector<SketchCurve2D>& curves,
                                 const ProjectedFootprint2D& footprint,
                                 double wStart,
                                 double wEnd,
                                 TopoDS_Shape& outSheet,
                                 std::string& outError)
{
    try {
        BRep_Builder builder;
        TopoDS_Compound comp;
        builder.MakeCompound(comp);
        int count = 0;

        for (const auto& c : curves) {
            if (c.points.size() < 2ULL) continue;
            TopoDS_Wire wireXY;
            if (!buildWireXYFromPolyline(c.points, c.closed, wireXY)) {
                outError = "Failed to build open 2D cutting wire.";
                return false;
            }
            TopoDS_Shape sheet = extrudeLocalShapeToWorld(wireXY, footprint.plane, footprint.projDir, wStart, wEnd);
            if (sheet.IsNull()) {
                outError = "Failed to extrude open cutting wire into cutting sheet.";
                return false;
            }
            if (count == 0) outSheet = sheet;
            builder.Add(comp, sheet);
            count++;
        }
        if (count == 0) {
            outError = "No valid open cutting curves supplied.";
            return false;
        }
        if (count > 1) outSheet = comp;
        return true;
    } catch (const Standard_Failure& ex) {
        outError = std::string("OCCT open-sheet extrusion failure: ") +
                   (ex.GetMessageString() ? ex.GetMessageString() : "unknown");
        return false;
    }
}

bool buildFusedGapStripPrisms(const std::vector<SketchCurve2D>& curves,
                              const std::vector<bool>& startSnapped,
                              const std::vector<bool>& endSnapped,
                              const ProjectionPlaneFrame& plane,
                              const Eigen::Vector3d& projDir,
                              double wStart,
                              double wEnd,
                              double panelGapMm,
                              CornerJoinStyle joinStyle,
                              TopoDS_Shape& outFusedPrism,
                              std::vector<TopoDS_Shape>& outFallbackIndividualPrisms,
                              std::string& outError)
{
    outFusedPrism.Nullify();
    outFallbackIndividualPrisms.clear();
    const double halfW = 0.5 * panelGapMm;

    std::vector<TopoDS_Shape> stripFacesXY;
    stripFacesXY.reserve(curves.size());
    for (size_t i = 0; i < curves.size(); ++i) {
        const bool sFlat = (i < startSnapped.size()) ? startSnapped[i] : false;
        const bool eFlat = (i < endSnapped.size()) ? endSnapped[i] : false;
        TopoDS_Shape faceXY;
        if (!buildSingleCurveStripFaceXY(curves[i], halfW, sFlat, eFlat, joinStyle, faceXY)) {
            outError = "Failed to build 2D gap strip face for split curve " + std::to_string(i);
            return false;
        }
        stripFacesXY.push_back(faceXY);
    }

    // Build individual prisms for guaranteed fallback
    for (const auto& fxy : stripFacesXY) {
        TopoDS_Shape p = extrudeLocalShapeToWorld(fxy, plane, projDir, wStart, wEnd);
        if (!p.IsNull()) outFallbackIndividualPrisms.push_back(p);
    }
    if (outFallbackIndividualPrisms.empty()) {
        outError = "Failed to extrude gap strip prism(s).";
        return false;
    }

    if (stripFacesXY.size() == 1ULL) {
        outFusedPrism = outFallbackIndividualPrisms.front();
        return true;
    }

    // 2D Boolean Fuse of all strip faces in XY (merges T-junctions & crossings cleanly!)
    try {
        TopoDS_Shape fusedXY = stripFacesXY.front();
        bool fuseOk = true;
        for (size_t i = 1; i < stripFacesXY.size(); ++i) {
            BRepAlgoAPI_Fuse fuser(fusedXY, stripFacesXY[i]);
            fuser.SetNonDestructive(Standard_True);
            fuser.SetFuzzyValue(1e-4);
            fuser.Build();
            if (!fuser.IsDone() || fuser.Shape().IsNull()) {
                fuseOk = false;
                break;
            }
            fusedXY = fuser.Shape();
        }
        if (fuseOk) {
            ShapeUpgrade_UnifySameDomain unifier(fusedXY, Standard_True, Standard_True, Standard_False);
            unifier.SetLinearTolerance(1e-4);
            unifier.Build();
            if (!unifier.Shape().IsNull() && BRepCheck_Analyzer(unifier.Shape()).IsValid() == Standard_True) {
                fusedXY = unifier.Shape();
            }
            TopoDS_Shape fusedPrism = extrudeLocalShapeToWorld(fusedXY, plane, projDir, wStart, wEnd);
            if (!fusedPrism.IsNull() && BRepCheck_Analyzer(fusedPrism).IsValid() == Standard_True) {
                outFusedPrism = fusedPrism;
                return true;
            }
        }
    } catch (const Standard_Failure&) {
        // Fallback prisms remain available
    }

    // Even if 2D fuse failed, outFallbackIndividualPrisms is populated so caller can cut sequentially
    return true;
}

} // namespace TubeCAD::SurfaceBRep::Detail
