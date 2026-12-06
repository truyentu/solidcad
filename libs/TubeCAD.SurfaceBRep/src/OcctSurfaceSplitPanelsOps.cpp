// libs/TubeCAD.SurfaceBRep/src/OcctSurfaceSplitPanelsOps.cpp
// Layer 2 headless OCCT Split Panels + Gap (3-5 mm) + stable panelUid matching (INS-SF-04/F04).

#include <TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h>
#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>

#include "OcctCutStripBuilder.h"
#include "OcctFootprintValidator.h"
#include "OcctTrimSplitCommon.h"
#include "PanelUidMatcher.h"

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepLib.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_MapOfShape.hxx>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace TubeCAD::SurfaceBRep {

namespace {

double distSqPtSeg2D(const Eigen::Vector2d& p, const Eigen::Vector2d& a, const Eigen::Vector2d& b) noexcept
{
    const Eigen::Vector2d ab = b - a;
    const double len2 = ab.squaredNorm();
    const double t = (len2 > 1e-18) ? std::clamp((p - a).dot(ab) / len2, 0.0, 1.0) : 0.0;
    return (p - (a + t * ab)).squaredNorm();
}

} // namespace

namespace Detail {

bool validateSplitCurvesKeepBothSides(const ProjectedFootprint2D& footprint,
                                      const std::vector<SketchCurve2D>& curves,
                                      double halfW,
                                      std::string& outError)
{
    const double probeOff = halfW + 0.15;
    const double clearTol2 = (halfW + 0.05) * (halfW + 0.05);

    for (size_t ci = 0; ci < curves.size(); ++ci) {
        const auto& c = curves[ci];
        const size_t m = c.points.size();
        const size_t segs = c.closed ? m : (m - 1ULL);
        if (segs == 0ULL) continue;

        // Cumulative arc length along curve ci to skip local neighborhood on self-distance checks
        std::vector<double> arcAt(segs + 1ULL, 0.0);
        for (size_t s = 0; s < segs; ++s) {
            arcAt[s + 1ULL] = arcAt[s] + (c.points[(s + 1ULL) % m] - c.points[s]).norm();
        }
        const double totalArc = arcAt.back();

        int insideCount = 0;
        int leftSurvived = 0;
        int rightSurvived = 0;

        auto sideClearOfStrips = [&](const Eigen::Vector2d& probe, double selfArcPos) -> bool {
            if (!footprint.pointInsideOrNearFootprint(probe, 0.0)) return false;
            for (size_t cj = 0; cj < curves.size(); ++cj) {
                const auto& o = curves[cj];
                const size_t om = o.points.size();
                const size_t oSegs = o.closed ? om : (om - 1ULL);
                for (size_t os = 0; os < oSegs; ++os) {
                    if (cj == ci) {
                        const double segMidArc = 0.5 * (arcAt[os] + arcAt[os + 1ULL]);
                        double dArc = std::abs(segMidArc - selfArcPos);
                        if (c.closed) dArc = std::min(dArc, totalArc - dArc);
                        if (dArc < 3.0 * halfW) continue;
                    }
                    if (distSqPtSeg2D(probe, o.points[os], o.points[(os + 1ULL) % om]) < clearTol2) {
                        return false;
                    }
                }
            }
            return true;
        };

        for (size_t s = 0; s < segs; ++s) {
            const Eigen::Vector2d& a = c.points[s];
            const Eigen::Vector2d& b = c.points[(s + 1ULL) % m];
            const Eigen::Vector2d ab = b - a;
            const double len = ab.norm();
            if (len < 1e-6) continue;
            if (!footprint.segmentIntersectsFootprint(a, b)) continue;

            const Eigen::Vector2d n(-ab.y() / len, ab.x() / len);
            const int nSub = std::clamp(static_cast<int>(std::ceil(len / std::max(1.5, halfW))), 2, 48);
            for (int k = 0; k < nSub; ++k) {
                const double frac = (static_cast<double>(k) + 0.5) / static_cast<double>(nSub);
                const Eigen::Vector2d q = a + frac * ab;
                if (!footprint.pointInsideOrNearFootprint(q, 0.0)) continue;
                insideCount++;
                const double selfArc = arcAt[s] + frac * len;
                if (sideClearOfStrips(q + probeOff * n, selfArc)) leftSurvived++;
                if (sideClearOfStrips(q - probeOff * n, selfArc)) rightSurvived++;
            }
        }

        if (insideCount > 0 && (leftSurvived == 0 || rightSurvived == 0)) {
            outError = "panelGapMm wipes out an entire panel adjacent to split curve " + std::to_string(ci) + ".";
            return false;
        }
    }
    return true;
}

} // namespace Detail

SplitPanelsResult OcctSurfaceTrimSplitOps::splitPanelsWithGap(
    const TopoDS_Shape& targetShape,
    const SplitPanelsOptions& opts)
{
    const auto t0 = std::chrono::steady_clock::now();
    SplitPanelsResult res;
    auto finish = [&]() -> SplitPanelsResult {
        res.elapsedMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        return res;
    };

    if (targetShape.IsNull() || SurfaceBRepOps::countFaces(targetShape) == 0) {
        res.errorCode = "ERR_INVALID_INPUT";
        res.errorMessage = "Target shape is null or has zero faces.";
        return finish();
    }
    if (!std::isfinite(opts.panelGapMm) || opts.panelGapMm < 0.5 || opts.panelGapMm > 20.0) {
        res.errorCode = "ERR_INVALID_GAP";
        res.errorMessage = "panelGapMm must be finite and within [0.5, 20.0] mm.";
        return finish();
    }
    if (!std::isfinite(opts.fuzzyTolMm) || opts.fuzzyTolMm <= 0.0) {
        res.errorCode = "ERR_INVALID_INPUT";
        res.errorMessage = "fuzzyTolMm must be finite and positive.";
        return finish();
    }

    Eigen::Vector3d projDir;
    if (!Detail::resolveProjectionDirection(opts.plane, opts.projectionMode,
                                            opts.customDirection, projDir, res.errorMessage)) {
        res.errorCode = "ERR_INVALID_INPUT";
        return finish();
    }

    const bool isSolid = Detail::hasSolidSubshape(targetShape);
    const bool forwardOnly = (opts.projectionMode == ProjectionDirectionMode::Forward);
    const Detail::ProjectedFootprint2D fp =
        Detail::buildProjectedFootprint2D(targetShape, opts.plane, projDir, forwardOnly, 0.4);
    if (!fp.valid) {
        res.errorCode = "ERR_NO_INTERSECTION";
        res.errorMessage = "Target shape has no geometry in the active projection half-space.";
        return finish();
    }

    const double minFootprintSpan = std::min(fp.uvMax.x() - fp.uvMin.x(), fp.uvMax.y() - fp.uvMin.y());
    if (opts.panelGapMm >= 0.5 * minFootprintSpan) {
        res.errorCode = "ERR_GAP_TOO_LARGE";
        res.errorMessage = "panelGapMm exceeds half of target projected extent.";
        return finish();
    }

    const double snapTol = std::max(0.5, 0.5 * opts.panelGapMm);
    const Detail::CurveValidationOutput val =
        Detail::validateSketchCurvesCompleteness(fp, opts.splitCurves, forwardOnly, snapTol, 0.05);
    if (!val.validInput) {
        res.errorCode = "ERR_INVALID_INPUT";
        res.errorMessage = val.errorMessage;
        return finish();
    }
    if (!val.complete) {
        res.errorCode = "ERR_SPLIT_CURVE_INCOMPLETE";
        res.errorMessage = val.errorMessage;
        res.openEndpointLocations3D = val.dangling3D;
        res.openEndpointLocations2D = val.dangling2D;
        return finish();
    }
    if (!val.hasFootprintIntersection) {
        res.errorCode = "ERR_NO_INTERSECTION";
        res.errorMessage = "Projected split curves do not intersect target shape.";
        return finish();
    }

    // For oblique CustomDir, construct an orthonormal strip plane perpendicular to projDir
    // so extruded seam walls maintain exact 3D gap = panelGapMm while keeping identical 3D cut rays.
    const bool isOblique = (std::abs(projDir.dot(opts.plane.normal)) < 1.0 - 1e-9);
    const ProjectionPlaneFrame stripPlane = isOblique
        ? ProjectionPlaneFrame::fromOriginUNormal(opts.plane.origin, opts.plane.uAxis, projDir)
        : opts.plane;
    std::vector<SketchCurve2D> stripCurves = val.cleanedCurves;
    if (isOblique) {
        for (auto& c : stripCurves) {
            for (auto& pt : c.points) {
                pt = stripPlane.projectToPlane(opts.plane.toWorld(pt, 0.0));
            }
        }
    }
    const Detail::ProjectedFootprint2D stripFp = isOblique
        ? Detail::buildProjectedFootprint2D(targetShape, stripPlane, projDir, forwardOnly, 0.4)
        : fp;

    // Chain end-to-end curves (L-junctions / collinear splits) into single polylines so corners get
    // clean Round/Miter joins, and recompute true interior T-junction snap flags.
    std::vector<bool> startSnapped;
    std::vector<bool> endSnapped;
    Detail::chainEndToEndSplitCurves(stripCurves, snapTol, startSnapped, endSnapped);

    if (!Detail::validateSplitCurvesKeepBothSides(stripFp, stripCurves, 0.5 * opts.panelGapMm, res.errorMessage)) {
        res.errorCode = "ERR_GAP_TOO_LARGE";
        return finish();
    }

    const double wMargin = std::max(50.0, 0.5 * (stripFp.wMax - stripFp.wMin) + 25.0);
    const double wStart = forwardOnly ? ((stripFp.wMin >= -1e-3) ? -1.0 : 0.0) : (stripFp.wMin - wMargin);
    const double wEnd = stripFp.wMax + wMargin;

    TopTools_MapOfShape origTargetEdges;
    for (TopExp_Explorer eExp(targetShape, TopAbs_EDGE); eExp.More(); eExp.Next()) {
        origTargetEdges.Add(eExp.Current());
    }

    TopoDS_Shape fusedPrism;
    std::vector<TopoDS_Shape> fallbackPrisms;
    if (!Detail::buildFusedGapStripPrisms(stripCurves, startSnapped, endSnapped,
                                          stripPlane, projDir, wStart, wEnd, opts.panelGapMm,
                                          opts.cornerJoinStyle, fusedPrism, fallbackPrisms, res.errorMessage)) {
        res.errorCode = "ERR_CUT_STRIP_FAILED";
        return finish();
    }

    try {
        TopoDS_Shape cutResult;
        TopTools_MapOfShape targetOrigOrModFaces;
        bool cutOk = false;

        if (!fusedPrism.IsNull()) {
            BRepAlgoAPI_Cut cutter(targetShape, fusedPrism);
            cutter.SetNonDestructive(Standard_True);
            cutter.SetRunParallel(Standard_True);
            cutter.SetFuzzyValue(opts.fuzzyTolMm);
            cutter.Build();
            if (cutter.IsDone() && !cutter.Shape().IsNull()) {
                cutResult = cutter.Shape();
                targetOrigOrModFaces = Detail::collectSurvivingTargetFaces(targetShape, nullptr, cutter);
                cutOk = true;
            }
        }

        if (!cutOk && !fallbackPrisms.empty()) {
            TopoDS_Shape cur = targetShape;
            TopTools_MapOfShape tracked;
            bool hasTracked = false;
            cutOk = true;
            for (const auto& p : fallbackPrisms) {
                BRepAlgoAPI_Cut cutter(cur, p);
                cutter.SetNonDestructive(Standard_True);
                cutter.SetRunParallel(Standard_True);
                cutter.SetFuzzyValue(opts.fuzzyTolMm);
                cutter.Build();
                if (!cutter.IsDone() || cutter.Shape().IsNull()) {
                    cutOk = false;
                    break;
                }
                tracked = Detail::collectSurvivingTargetFaces(cur, hasTracked ? &tracked : nullptr, cutter);
                hasTracked = true;
                cur = cutter.Shape();
            }
            if (cutOk) {
                cutResult = cur;
                targetOrigOrModFaces = tracked;
            }
        }

        if (!cutOk || cutResult.IsNull()) {
            res.errorCode = "ERR_BOOLEAN_FAILED";
            res.errorMessage = "BRepAlgoAPI_Cut failed while splitting panels with gap.";
            return finish();
        }

        const TopTools_MapOfShape noBlock;
        auto rawPieces = Detail::extractPiecesFromShape(cutResult, isSolid, noBlock, opts.fuzzyTolMm);
        const auto masterStats = Detail::computeShapeGeometryStats(targetShape, isSolid);

        struct TempPiece {
            TopoDS_Shape shape;
            Detail::ShapeGeometryStats stats;
            std::vector<TopoDS_Shape> seamWalls;
            bool valid = false;
        };
        std::vector<TempPiece> kept;
        double totalArea = 0.0;

        for (auto& piece : rawPieces) {
            const auto st = Detail::computeShapeGeometryStats(piece, isSolid);
            if (st.surfaceAreaMm2 < opts.minSliverAreaMm2 || (isSolid && st.volumeMm3 < 1e-4)) {
                res.filteredSliverCount++;
                continue;
            }

            const double minPanelExtent = Detail::computeMinProjectedExtentMm(piece, stripPlane, projDir);
            if (opts.panelGapMm >= 0.5 * minPanelExtent) {
                res.errorCode = "ERR_GAP_TOO_LARGE";
                res.errorMessage = "panelGapMm >= 0.5 * minPanelExtent on a resulting panel.";
                return finish();
            }

            TopTools_MapOfShape pieceOrigFaces;
            for (TopExp_Explorer fExp(piece, TopAbs_FACE); fExp.More(); fExp.Next()) {
                if (targetOrigOrModFaces.Contains(fExp.Current())) {
                    pieceOrigFaces.Add(fExp.Current());
                }
            }

            BRepLib::BuildCurves3d(piece, 1e-6);
            const bool valid = Detail::validateOrFixShape(piece, isSolid, opts.fuzzyTolMm, &pieceOrigFaces, nullptr);
            Detail::simplifyRedundantEdgeKnots(piece, 1e-7, &origTargetEdges);

            std::vector<TopoDS_Shape> seamWalls;
            if (isSolid) {
                for (TopExp_Explorer fExp(piece, TopAbs_FACE); fExp.More(); fExp.Next()) {
                    if (!pieceOrigFaces.Contains(fExp.Current())) {
                        seamWalls.push_back(fExp.Current());
                    }
                }
            }

            totalArea += st.surfaceAreaMm2;
            kept.push_back({piece, st, std::move(seamWalls), valid});
        }

        if (kept.size() < 2ULL) {
            res.errorCode = "ERR_GAP_TOO_LARGE";
            res.errorMessage = "Split produced fewer than 2 valid panels (gap too large or non-separating curves).";
            return finish();
        }

        std::vector<PanelSignature> sigs;
        sigs.reserve(kept.size());
        for (const auto& k : kept) {
            sigs.push_back(Detail::buildPanelSignature(k.stats, masterStats.bboxMin, masterStats.bboxMax, totalArea));
        }
        const std::vector<uint64_t> uids =
            Detail::matchPanelUidsHungarian(opts.previousPanels, sigs, opts.nextUidSeed);

        res.allPanelsValid = true;
        res.panels.reserve(kept.size());
        for (size_t i = 0; i < kept.size(); ++i) {
            SplitPanelPiece pp;
            pp.panelUid = uids[i];
            pp.shape = kept[i].shape;
            pp.isSolid = isSolid;
            pp.isBRepValid = kept[i].valid;
            pp.faceCount = SurfaceBRepOps::countFaces(kept[i].shape);
            pp.surfaceAreaMm2 = kept[i].stats.surfaceAreaMm2;
            pp.volumeMm3 = kept[i].stats.volumeMm3;
            pp.signature = sigs[i];
            pp.signature.panelUid = uids[i];
            pp.seamWallFaces = std::move(kept[i].seamWalls);
            if (!pp.isBRepValid) res.allPanelsValid = false;
            res.panels.push_back(std::move(pp));
        }

        std::sort(res.panels.begin(), res.panels.end(), [](const SplitPanelPiece& a, const SplitPanelPiece& b) {
            return a.panelUid < b.panelUid;
        });

        std::vector<TopoDS_Shape> panelShapes;
        panelShapes.reserve(res.panels.size());
        for (const auto& pp : res.panels) panelShapes.push_back(pp.shape);
        res.combinedCompound = Detail::combineShapes(panelShapes);

        const auto gapStats = Detail::measureOppositeSeamGaps(res.panels, stripPlane, projDir, opts.panelGapMm);
        res.measuredGapMinMm = gapStats.minMm;
        res.measuredGapMeanMm = gapStats.meanMm;
        res.measuredGapMaxMm = gapStats.maxMm;
        res.gapMeasurementPairCount = gapStats.pairCount;

        res.ok = res.allPanelsValid && res.panels.size() >= 2ULL;
        if (!res.ok) {
            res.errorCode = "ERR_BREP_INVALID";
            res.errorMessage = "One or more split panels failed BRepCheck_Analyzer validation.";
        }
    } catch (const Standard_Failure& ex) {
        res.errorCode = "ERR_OCCT_EXCEPTION";
        res.errorMessage = std::string("OCCT Standard_Failure during splitPanelsWithGap: ") +
                           (ex.GetMessageString() ? ex.GetMessageString() : "unknown");
    }
    return finish();
}

} // namespace TubeCAD::SurfaceBRep
