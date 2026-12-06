// libs/TubeCAD.SurfaceBRep/src/OcctPatchBridge.cpp
// Layer 2 headless OCCT 7.9.0 Sub-D to NURBS B-Rep bridge (Direct C2 Boehm + Transition Split).

#include <TubeCAD/SurfaceBRep/OcctPatchBridge.h>
#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>

#include "OcctEvG1Refiner.h"
#include "OcctFaceProvenanceTracker.h"
#include "OcctPatchPacking.h"

#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepLib.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Geom2d_Line.hxx>
#include <Geom_BSplineCurve.hxx>
#include <ShapeBuild_ReShape.hxx>
#include <ShapeFix_Shape.hxx>
#include <Standard_Failure.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColgp_Array2OfPnt.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Dir2d.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>

#include <chrono>
#include <cmath>
#include <utility>

namespace TubeCAD::SurfaceBRep {

namespace {

void boehmInsertKnotCubic(std::vector<double>& knots,
                          std::vector<Eigen::Vector3d>& poles,
                          double t)
{
    constexpr int p = 3;
    // Locate k such that knots[k] <= t < knots[k+1] (valid range: p <= k <= nKnots - p - 1)
    int k = -1;
    const int nKnots = static_cast<int>(knots.size());
    for (int i = p; i < nKnots - p; ++i) {
        if (knots[static_cast<size_t>(i)] <= t && t < knots[static_cast<size_t>(i + 1)]) {
            k = i;
            break;
        }
    }
    if (k < 0) return;

    const int nPoles = static_cast<int>(poles.size());
    std::vector<Eigen::Vector3d> nextPoles(static_cast<size_t>(nPoles + 1));
    for (int i = 0; i <= k - p; ++i) {
        nextPoles[static_cast<size_t>(i)] = poles[static_cast<size_t>(i)];
    }
    for (int i = k - p + 1; i <= k; ++i) {
        const double denom = knots[static_cast<size_t>(i + p)] - knots[static_cast<size_t>(i)];
        const double alpha = (std::abs(denom) > 1e-15) ? ((t - knots[static_cast<size_t>(i)]) / denom) : 0.0;
        nextPoles[static_cast<size_t>(i)] =
            (1.0 - alpha) * poles[static_cast<size_t>(i - 1)] + alpha * poles[static_cast<size_t>(i)];
    }
    for (int i = k + 1; i <= nPoles; ++i) {
        nextPoles[static_cast<size_t>(i)] = poles[static_cast<size_t>(i - 1)];
    }
    poles.swap(nextPoles);
    knots.insert(knots.begin() + (k + 1), t);
}

TopoDS_Face buildFaceFromBlock(const Handle(Geom_BSplineSurface)& surf,
                               const Detail::PackedRegularBlock& block,
                               int& outTransitionSplits)
{
    const int M = block.numSpansU;
    const int N = block.numSpansV;

    // Collect ordered CCW perimeter UV waypoints around [0,M] x [0,N].
    // Split every shared (non-open) integer span boundary so packed blocks are 100% edge-conformal
    // with adjacent unpacked patches, AND explicitly split transition spans at k + 0.5!
    std::vector<std::pair<double, double>> uvLoop;
    uvLoop.reserve(static_cast<size_t>(4 * (M + N)));

    // 1. Bottom edge: v = 0, u = 0 -> M
    for (int i = 0; i < M; ++i) {
        if (i == 0 || !block.bottomOpen[static_cast<size_t>(i)] ||
            !block.bottomOpen[static_cast<size_t>(i - 1)]) {
            uvLoop.emplace_back(static_cast<double>(i), 0.0);
        }
        if (block.bottomTransition[static_cast<size_t>(i)]) {
            uvLoop.emplace_back(static_cast<double>(i) + 0.5, 0.0);
            outTransitionSplits++;
        }
    }
    // 2. Right edge: u = M, v = 0 -> N
    for (int j = 0; j < N; ++j) {
        if (j == 0 || !block.rightOpen[static_cast<size_t>(j)] ||
            !block.rightOpen[static_cast<size_t>(j - 1)]) {
            uvLoop.emplace_back(static_cast<double>(M), static_cast<double>(j));
        }
        if (block.rightTransition[static_cast<size_t>(j)]) {
            uvLoop.emplace_back(static_cast<double>(M), static_cast<double>(j) + 0.5);
            outTransitionSplits++;
        }
    }
    // 3. Top edge: v = N, u = M -> 0
    for (int i = M; i > 0; --i) {
        if (i == M || !block.topOpen[static_cast<size_t>(i - 1)] ||
            !block.topOpen[static_cast<size_t>(i)]) {
            uvLoop.emplace_back(static_cast<double>(i), static_cast<double>(N));
        }
        if (block.topTransition[static_cast<size_t>(i - 1)]) {
            uvLoop.emplace_back(static_cast<double>(i) - 0.5, static_cast<double>(N));
            outTransitionSplits++;
        }
    }
    // 4. Left edge: u = 0, v = N -> 0
    for (int j = N; j > 0; --j) {
        if (j == N || !block.leftOpen[static_cast<size_t>(j - 1)] ||
            !block.leftOpen[static_cast<size_t>(j)]) {
            uvLoop.emplace_back(0.0, static_cast<double>(j));
        }
        if (block.leftTransition[static_cast<size_t>(j - 1)]) {
            uvLoop.emplace_back(0.0, static_cast<double>(j) - 0.5);
            outTransitionSplits++;
        }
    }

    const size_t nPts = uvLoop.size();
    std::vector<TopoDS_Vertex> verts(nPts);
    for (size_t i = 0; i < nPts; ++i) {
        const gp_Pnt pt = surf->Value(uvLoop[i].first, uvLoop[i].second);
        verts[i] = BRepBuilderAPI_MakeVertex(pt);
    }

    BRepBuilderAPI_MakeWire wireMaker;
    for (size_t i = 0; i < nPts; ++i) {
        const size_t j = (i + 1) % nPts;
        const double u0 = uvLoop[i].first, v0 = uvLoop[i].second;
        const double u1 = uvLoop[j].first, v1 = uvLoop[j].second;
        const double du = u1 - u0, dv = v1 - v0;
        const double len = std::hypot(du, dv);
        if (len <= 1e-12) continue;

        Handle(Geom2d_Line) line2d = new Geom2d_Line(gp_Pnt2d(u0, v0), gp_Dir2d(du / len, dv / len));
        BRepBuilderAPI_MakeEdge edgeMaker(line2d, surf, verts[i], verts[j], 0.0, len);
        if (!edgeMaker.IsDone()) return TopoDS_Face();
        wireMaker.Add(edgeMaker.Edge());
    }
    if (!wireMaker.IsDone()) return TopoDS_Face();

    TopoDS_Wire wire = wireMaker.Wire();
    BRepLib::BuildCurves3d(wire, 1e-6);

    // Strip mathematically redundant internal knots on 3D boundary curves (e.g., 6-pole cubic
    // endcap boundaries that are exact single-span 4-pole Beziers). Preserves exact C(t)
    // parameterization on [first, last] so SameParameter holds to ~1e-14 mm while eliminating
    // Parasolid STEP import warnings on redundant multi-span edge curves.
    BRep_Builder edgeUpdater;
    for (TopExp_Explorer eExp(wire, TopAbs_EDGE); eExp.More(); eExp.Next()) {
        TopoDS_Edge edge = TopoDS::Edge(eExp.Current());
        TopLoc_Location loc;
        Standard_Real first = 0.0, last = 0.0;
        Handle(Geom_Curve) c3d = BRep_Tool::Curve(edge, loc, first, last);
        Handle(Geom_BSplineCurve) bsc = Handle(Geom_BSplineCurve)::DownCast(c3d);
        if (bsc.IsNull() || bsc->Degree() != 3 || bsc->NbKnots() <= 2) continue;
        Handle(Geom_BSplineCurve) simplified = Handle(Geom_BSplineCurve)::DownCast(bsc->Copy());
        bool removedAny = false;
        for (int ki = simplified->NbKnots() - 1; ki >= 2; --ki) {
            if (simplified->RemoveKnot(ki, 0, 1e-7)) {
                removedAny = true;
            }
        }
        if (removedAny) {
            edgeUpdater.UpdateEdge(edge, simplified, loc, 1e-7);
        }
    }

    BRepBuilderAPI_MakeFace faceMaker(surf, wire, Standard_True);
    if (!faceMaker.IsDone()) return TopoDS_Face();
    return faceMaker.Face();
}

} // namespace

std::vector<Eigen::Vector3d> OcctPatchBridge::clampUniformCubicRow(
    const std::vector<Eigen::Vector3d>& uniformPoles)
{
    if (uniformPoles.size() < 4ULL) return {};
    const int M = static_cast<int>(uniformPoles.size()) - 3;

    // Uniform knot vector [-3, -2, -1, 0, 1, ..., M, M+1, M+2, M+3] (length M + 7)
    std::vector<double> knots(static_cast<size_t>(M + 7));
    for (int i = 0; i < M + 7; ++i) {
        knots[static_cast<size_t>(i)] = static_cast<double>(i - 3);
    }
    std::vector<Eigen::Vector3d> poles = uniformPoles;

    // Insert 0.0 three times to raise multiplicity at u=0 from 1 -> 4
    for (int k = 0; k < 3; ++k) {
        boehmInsertKnotCubic(knots, poles, 0.0);
    }
    // Insert M three times to raise multiplicity at u=M from 1 -> 4
    for (int k = 0; k < 3; ++k) {
        boehmInsertKnotCubic(knots, poles, static_cast<double>(M));
    }

    // Active clamped poles live at indices [3 .. 3 + M + 2] (exact count M + 3)
    return std::vector<Eigen::Vector3d>(poles.begin() + 3, poles.begin() + (3 + M + 3));
}

Handle(Geom_BSplineSurface) OcctPatchBridge::buildDirectC2BSplineSurface(
    int numSpansU, int numSpansV,
    const std::vector<Eigen::Vector3d>& uniformGridRowMajor)
{
    if (numSpansU < 1 || numSpansV < 1) return {};
    const int nU = numSpansU + 3;
    const int nV = numSpansV + 3;
    if (static_cast<int>(uniformGridRowMajor.size()) != nU * nV) return {};

    // 1. Clamp every row along U
    std::vector<Eigen::Vector3d> rowClamped(static_cast<size_t>(nU * nV));
    for (int r = 0; r < nV; ++r) {
        std::vector<Eigen::Vector3d> row(uniformGridRowMajor.begin() + r * nU,
                                         uniformGridRowMajor.begin() + (r + 1) * nU);
        const auto clamped = clampUniformCubicRow(row);
        if (static_cast<int>(clamped.size()) != nU) return {};
        for (int c = 0; c < nU; ++c) {
            rowClamped[static_cast<size_t>(r * nU + c)] = clamped[static_cast<size_t>(c)];
        }
    }

    // 2. Clamp every column along V
    TColgp_Array2OfPnt occtPoles(1, nU, 1, nV);
    for (int c = 0; c < nU; ++c) {
        std::vector<Eigen::Vector3d> col(static_cast<size_t>(nV));
        for (int r = 0; r < nV; ++r) {
            col[static_cast<size_t>(r)] = rowClamped[static_cast<size_t>(r * nU + c)];
        }
        const auto clamped = clampUniformCubicRow(col);
        if (static_cast<int>(clamped.size()) != nV) return {};
        for (int r = 0; r < nV; ++r) {
            const auto& p = clamped[static_cast<size_t>(r)];
            occtPoles.SetValue(c + 1, r + 1, gp_Pnt(p.x(), p.y(), p.z()));
        }
    }

    // 3. Direct clamped C2 cubic knot vectors: knots [0..M], mults [4, 1, ..., 1, 4]
    TColStd_Array1OfReal uKnots(1, numSpansU + 1);
    TColStd_Array1OfInteger uMults(1, numSpansU + 1);
    for (int i = 0; i <= numSpansU; ++i) {
        uKnots.SetValue(i + 1, static_cast<double>(i));
        uMults.SetValue(i + 1, (i == 0 || i == numSpansU) ? 4 : 1);
    }

    TColStd_Array1OfReal vKnots(1, numSpansV + 1);
    TColStd_Array1OfInteger vMults(1, numSpansV + 1);
    for (int j = 0; j <= numSpansV; ++j) {
        vKnots.SetValue(j + 1, static_cast<double>(j));
        vMults.SetValue(j + 1, (j == 0 || j == numSpansV) ? 4 : 1);
    }

    try {
        return new Geom_BSplineSurface(occtPoles, uKnots, vKnots, uMults, vMults, 3, 3);
    } catch (const Standard_Failure&) {
        return {};
    }
}

TopoDS_Face OcctPatchBridge::buildFaceWithTransitionSplits(
    const Handle(Geom_BSplineSurface)& surf,
    uint8_t transitionMask,
    int& outSplitsAdded)
{
    if (surf.IsNull()) return TopoDS_Face();
    Detail::PackedRegularBlock b;
    b.numSpansU = 1;
    b.numSpansV = 1;
    b.bottomTransition = {(transitionMask & 1U) != 0U};
    b.rightTransition = {(transitionMask & 2U) != 0U};
    b.topTransition = {(transitionMask & 4U) != 0U};
    b.leftTransition = {(transitionMask & 8U) != 0U};
    b.bottomOpen = {false};
    b.rightOpen = {false};
    b.topOpen = {false};
    b.leftOpen = {false};
    return buildFaceFromBlock(surf, b, outSplitsAdded);
}

BRepConversionResult OcctPatchBridge::convert(const SubDCore::SubDCage& cage,
                                              const BRepConversionOptions& opts) const
{
    const auto t0 = std::chrono::steady_clock::now();
    BRepConversionResult res;

    SubDCore::CageTopologyStats cageStats{};
    if (!cage.validate(cageStats, &res.errorMessage)) {
        return res;
    }

    SubDCore::OpenSubdivEvaluator evaluator;
    SubDCore::PatchExportOptions pOpts;
    pOpts.maxIsolationLevel = opts.maxIsolationLevel;
    pOpts.useInfSharpPatch = opts.useInfSharpPatch;
    pOpts.boundaryMode = opts.boundaryMode;
    if (!evaluator.initialize(cage, pOpts, &res.errorMessage)) {
        return res;
    }

    std::vector<SubDCore::BSplinePatchData> patches;
    if (!evaluator.extractBSplinePatches(patches, &res.errorMessage)) {
        return res;
    }

    res.rawPatchCount = static_cast<int>(patches.size());
    const bool doPack = (opts.packingMode == FacePackingMode::Normal);
    const Detail::PackingOutput packed = Detail::packRegularPatches(patches, doPack);
    res.regularPatchCount = packed.regularPatchCount;
    res.irregularPatchCount = packed.irregularPatchCount;
    res.packedBlockCount = static_cast<int>(packed.blocks.size());

    try {
        BRepBuilderAPI_Sewing sewer(opts.sewingToleranceMm);
        sewer.SetNonManifoldMode(Standard_False);

        int builtFaces = 0;
        std::vector<Detail::InputFaceProvenance> inputFaceProvs;
        inputFaceProvs.reserve(packed.blocks.size());
        for (const auto& block : packed.blocks) {
            Handle(Geom_BSplineSurface) surf;
            if (opts.enableBfrG1Refinement && !block.isRegular && block.memberPatchIndices.size() == 1ULL) {
                surf = Detail::buildBfrG1RefinedEndcapSurface(
                    patches[static_cast<size_t>(block.memberPatchIndices[0])], evaluator);
            }
            if (surf.IsNull()) {
                surf = buildDirectC2BSplineSurface(
                    block.numSpansU, block.numSpansV, block.uniformPolesRowMajor);
            }
            if (surf.IsNull()) {
                res.errorMessage = "Failed to build direct C2 Geom_BSplineSurface for patch block.";
                return res;
            }
            TopoDS_Face face = buildFaceFromBlock(surf, block, res.transitionSplitCount);
            if (face.IsNull()) {
                res.errorMessage = "Failed to build TopoDS_Face with transition splits.";
                return res;
            }
            sewer.Add(face);
            inputFaceProvs.push_back({face, block.groupTag, block.baseFaceIds});
            builtFaces++;
        }

        if (builtFaces == 0) {
            res.errorMessage = "No B-Rep faces produced from SubDCage.";
            return res;
        }

        sewer.Perform();
        TopoDS_Shape sewed = sewer.SewedShape();
        if (sewed.IsNull()) {
            res.errorMessage = "BRepBuilderAPI_Sewing produced a null shape.";
            return res;
        }

        res.freeEdgeCount = SurfaceBRepOps::countFreeEdges(sewed);
        TopoDS_Shape finalShape = sewed;
        if (finalShape.ShapeType() == TopAbs_FACE) {
            BRep_Builder shBld;
            TopoDS_Shell singleFaceShell;
            shBld.MakeShell(singleFaceShell);
            shBld.Add(singleFaceShell, finalShape);
            finalShape = singleFaceShell;
        }

        double cachedSolidVolMm3 = 0.0;
        if (opts.makeSolidIfClosed && cageStats.isClosedManifold && res.freeEdgeCount == 0) {
            TopExp_Explorer shellExp(sewed, TopAbs_SHELL);
            if (shellExp.More()) {
                TopoDS_Shell shell = TopoDS::Shell(shellExp.Current());
                shell.Closed(Standard_True);
                BRepBuilderAPI_MakeSolid solidMaker(shell);
                if (solidMaker.IsDone()) {
                    TopoDS_Solid solid = solidMaker.Solid();
                    cachedSolidVolMm3 = SurfaceBRepOps::computeVolumeMm3(solid);
                    if (cachedSolidVolMm3 < 0.0) {
                        solid.Reverse();
                        cachedSolidVolMm3 = -cachedSolidVolMm3;
                    }
                    finalShape = solid;
                    res.isSolid = true;
                }
            }
        }

        bool valid = (BRepCheck_Analyzer(finalShape).IsValid() == Standard_True);
        Handle(ShapeBuild_ReShape) fixCtx;
        if (!valid) {
            ShapeFix_Shape fixer(finalShape);
            fixer.SetPrecision(1e-4);
            fixer.SetMaxTolerance(std::max(opts.sewingToleranceMm * 5.0, 1e-2));
            fixer.Perform();
            TopoDS_Shape fixed = fixer.Shape();
            if (!fixed.IsNull()) {
                double fixedVolMm3 = res.isSolid ? SurfaceBRepOps::computeVolumeMm3(fixed) : 0.0;
                if (res.isSolid && fixedVolMm3 < 0.0) {
                    fixed.Reverse();
                    fixedVolMm3 = -fixedVolMm3;
                }
                if (BRepCheck_Analyzer(fixed).IsValid() == Standard_True) {
                    finalShape = fixed;
                    fixCtx = fixer.Context();
                    cachedSolidVolMm3 = fixedVolMm3;
                    valid = true;
                }
            }
        }

        res.shape = finalShape;
        res.isBRepValid = valid;
        res.faceCount = SurfaceBRepOps::countFaces(finalShape);
        res.freeEdgeCount = SurfaceBRepOps::countFreeEdges(finalShape);
        res.volumeMm3 = res.isSolid ? cachedSolidVolMm3 : 0.0;
        res.faceProvenance = Detail::buildFaceProvenanceMap(inputFaceProvs, sewer, fixCtx, finalShape);
        res.ok = !finalShape.IsNull() && res.faceCount > 0;
        if (!valid) {
            res.diagnosticCode = "ERR_BREP_CONVERT_INVALID";
            res.invalidFaceIndices = Detail::collectInvalidFaceIndices(finalShape);
            res.errorMessage = "BRepCheck_Analyzer reported invalid shape after sewing/fixing.";
        }
    } catch (const Standard_Failure& ex) {
        res.ok = false;
        res.errorMessage = std::string("OCCT Standard_Failure: ") +
            (ex.GetMessageString() ? ex.GetMessageString() : "unknown");
    } catch (const std::exception& ex) {
        res.ok = false;
        res.errorMessage = std::string("Exception: ") + ex.what();
    }

    res.convertTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return res;
}

} // namespace TubeCAD::SurfaceBRep
