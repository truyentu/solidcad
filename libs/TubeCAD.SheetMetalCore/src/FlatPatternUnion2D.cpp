// libs/TubeCAD.SheetMetalCore/src/FlatPatternUnion2D.cpp
// Internal Layer 2 Z=0 2D planar boolean union & bend-notch cutout helpers for FlatPatternEngine.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include "FlatPatternUnion2D.h"
#include "SheetMetalOcctHelpers.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <GeomAbs_CurveType.hxx>
#include <ShapeFix_Face.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::SheetMetalCore::detail {

namespace {

TopoDS_Face makeFlatFaceZ0(const Poly2D& polyCCW) {
    if (polyCCW.size() < 3U) return {};
    const Poly2D clean = ensureCCW(polyCCW);
    try {
        BRepBuilderAPI_MakeWire mw;
        const size_t n = clean.size();
        for (size_t i = 0; i < n; ++i) {
            const Vec2& a = clean[i];
            const Vec2& b = clean[(i + 1U) % n];
            if (vLen(vSub(b, a)) <= 1e-5) continue;
            BRepBuilderAPI_MakeEdge me(gp_Pnt(a.x, a.y, 0.0), gp_Pnt(b.x, b.y, 0.0));
            if (me.IsDone()) mw.Add(me.Edge());
        }
        if (!mw.IsDone()) return {};
        const gp_Pln xyPln(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0));
        BRepBuilderAPI_MakeFace mf(xyPln, mw.Wire(), Standard_True);
        if (!mf.IsDone()) return {};
        ShapeFix_Face fixer(mf.Face());
        fixer.FixOrientation();
        fixer.Perform();
        return fixer.Face();
    } catch (const Standard_Failure&) {
        return {};
    }
}

Poly2D extractWirePoly2D(const TopoDS_Wire& wire, const TopoDS_Face& face) {
    Poly2D pts;
    try {
        for (BRepTools_WireExplorer we(wire, face); we.More(); we.Next()) {
            const TopoDS_Edge& edge = we.Current();
            BRepAdaptor_Curve ac(edge);
            const double uFirst = ac.FirstParameter();
            const double uLast = ac.LastParameter();
            const bool rev = (edge.Orientation() == TopAbs_REVERSED);
            const double u0 = rev ? uLast : uFirst;
            const double u1 = rev ? uFirst : uLast;

            const int samples = (ac.GetType() == GeomAbs_Line) ? 1 : 12;
            for (int k = 0; k < samples; ++k) {
                const double t = static_cast<double>(k) / static_cast<double>(samples);
                const gp_Pnt gp = ac.Value(u0 + t * (u1 - u0));
                const Vec2 pt{gp.X(), gp.Y()};
                if (pts.empty() || vLen(vSub(pt, pts.back())) > 1e-4) {
                    pts.push_back(pt);
                }
            }
        }
        if (pts.size() >= 2U && vLen(vSub(pts.front(), pts.back())) <= 1e-4) {
            pts.pop_back();
        }
    } catch (const Standard_Failure&) {
    }
    return ensureCCW(std::move(pts));
}

} // namespace

Poly2D buildBendNotchCutPoly(Vec2 edgeEndPt,
                             Vec2 inwardAlongBend,
                             Vec2 perpDir,
                             const BendNotchRecord& nr) {
    const Vec2 u = vNorm(inwardAlongBend);
    const Vec2 n = vNorm(perpDir);
    const double hw = 0.5 * std::max(0.5, nr.widthMm);
    const double depth = std::max(0.5, nr.depthMm);
    const double extOut = 1.0;

    if (nr.shape == BendNotchShape::Rectangular) {
        return ensureCCW({
            vAdd(edgeEndPt, vAdd(vMul(-extOut, u), vMul(-hw, n))),
            vAdd(edgeEndPt, vAdd(vMul(depth, u), vMul(-hw, n))),
            vAdd(edgeEndPt, vAdd(vMul(depth, u), vMul(hw, n))),
            vAdd(edgeEndPt, vAdd(vMul(-extOut, u), vMul(hw, n)))
        });
    }
    if (nr.shape == BendNotchShape::Circular) {
        const double r = std::max(0.5, nr.radiusMm);
        Poly2D poly;
        const int segs = 12;
        poly.push_back(vAdd(edgeEndPt, vAdd(vMul(-extOut, u), vMul(-r, n))));
        for (int k = 0; k <= segs; ++k) {
            const double ang = -0.5 * kPi + kPi * (static_cast<double>(k) / segs);
            poly.push_back(vAdd(edgeEndPt, vAdd(vMul(r * std::cos(ang), u), vMul(r * std::sin(ang), n))));
        }
        poly.push_back(vAdd(edgeEndPt, vAdd(vMul(-extOut, u), vMul(r, n))));
        return ensureCCW(std::move(poly));
    }
    return ensureCCW({
        vAdd(edgeEndPt, vAdd(vMul(-extOut, u), vMul(-hw, n))),
        vAdd(edgeEndPt, vMul(-hw, n)),
        vAdd(edgeEndPt, vMul(depth, u)),
        vAdd(edgeEndPt, vMul(hw, n)),
        vAdd(edgeEndPt, vAdd(vMul(-extOut, u), vMul(hw, n)))
    });
}

Poly2D computeMergedOuterBoundary2D(const std::vector<Poly2D>& positivePolys,
                                    const std::vector<Poly2D>& notchCutPolys) {
    if (positivePolys.empty()) return {};
    if (positivePolys.size() == 1U && notchCutPolys.empty()) {
        return ensureCCW(positivePolys[0]);
    }
    try {
        TopTools_ListOfShape args;
        TopTools_ListOfShape tools;
        for (const auto& pp : positivePolys) {
            const TopoDS_Face f = makeFlatFaceZ0(pp);
            if (f.IsNull()) continue;
            if (args.IsEmpty()) args.Append(f);
            else tools.Append(f);
        }
        if (args.IsEmpty()) return ensureCCW(positivePolys[0]);

        TopoDS_Shape merged = args.First();
        if (!tools.IsEmpty()) {
            BRepAlgoAPI_Fuse fuser;
            fuser.SetRunParallel(Standard_False);
            fuser.SetFuzzyValue(2e-3);
            fuser.SetArguments(args);
            fuser.SetTools(tools);
            fuser.Build();
            if (fuser.IsDone() && !fuser.Shape().IsNull()) merged = fuser.Shape();
        }

        ShapeUpgrade_UnifySameDomain unifier(merged, Standard_True, Standard_True, Standard_False);
        unifier.SetLinearTolerance(1e-3);
        unifier.Build();
        if (!unifier.Shape().IsNull()) merged = unifier.Shape();

        if (!notchCutPolys.empty()) {
            TopTools_ListOfShape cutArgs;
            cutArgs.Append(merged);
            TopTools_ListOfShape cutTools;
            for (const auto& np : notchCutPolys) {
                const TopoDS_Face nf = makeFlatFaceZ0(np);
                if (!nf.IsNull()) cutTools.Append(nf);
            }
            if (!cutTools.IsEmpty()) {
                BRepAlgoAPI_Cut cutter;
                cutter.SetRunParallel(Standard_False);
                cutter.SetFuzzyValue(1e-3);
                cutter.SetArguments(cutArgs);
                cutter.SetTools(cutTools);
                cutter.Build();
                if (cutter.IsDone() && !cutter.Shape().IsNull()) merged = cutter.Shape();
            }
        }

        double bestArea = -1.0;
        Poly2D bestPoly;
        for (TopExp_Explorer fe(merged, TopAbs_FACE); fe.More(); fe.Next()) {
            const TopoDS_Face face = TopoDS::Face(fe.Current());
            const TopoDS_Wire ow = BRepTools::OuterWire(face);
            if (ow.IsNull()) continue;
            Poly2D poly = extractWirePoly2D(ow, face);
            const double area = std::abs(signedArea2D(poly));
            if (poly.size() >= 3U && area > bestArea) {
                bestArea = area;
                bestPoly = std::move(poly);
            }
        }
        if (!bestPoly.empty()) return bestPoly;
    } catch (const Standard_Failure&) {
    }
    return ensureCCW(positivePolys[0]);
}

} // namespace TubeCAD::SheetMetalCore::detail
