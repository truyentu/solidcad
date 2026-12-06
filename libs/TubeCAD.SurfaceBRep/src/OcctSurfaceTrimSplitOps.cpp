// libs/TubeCAD.SurfaceBRep/src/OcctSurfaceTrimSplitOps.cpp
// Layer 2 headless OCCT Overbuild & Trim (INS-SF-04/F03) + matchPanelUids facade.

#include <TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h>
#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>

#include "OcctCutStripBuilder.h"
#include "OcctFootprintValidator.h"
#include "OcctTrimSplitCommon.h"
#include "PanelUidMatcher.h"

#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepLib.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopTools_MapOfShape.hxx>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <unordered_set>

namespace TubeCAD::SurfaceBRep {

TrimBySketchResult OcctSurfaceTrimSplitOps::trimByProjectedSketch(
    const TopoDS_Shape& targetShape,
    const TrimBySketchOptions& opts)
{
    const auto t0 = std::chrono::steady_clock::now();
    TrimBySketchResult res;
    auto finish = [&]() -> TrimBySketchResult {
        res.elapsedMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        return res;
    };

    if (targetShape.IsNull() || SurfaceBRepOps::countFaces(targetShape) == 0) {
        res.errorCode = "ERR_INVALID_INPUT";
        res.errorMessage = "Target shape is null or has zero faces.";
        return finish();
    }
    if (!std::isfinite(opts.fuzzyTolMm) || opts.fuzzyTolMm <= 0.0) {
        res.errorCode = "ERR_INVALID_INPUT";
        res.errorMessage = "fuzzyTolMm must be finite and positive.";
        return finish();
    }

    res.isSolid = Detail::hasSolidSubshape(targetShape);
    res.inputFaceCount = SurfaceBRepOps::countFaces(targetShape);

    Eigen::Vector3d projDir;
    if (!Detail::resolveProjectionDirection(opts.plane, opts.projectionMode,
                                            opts.customDirection, projDir, res.errorMessage)) {
        res.errorCode = "ERR_INVALID_INPUT";
        return finish();
    }

    const bool forwardOnly = (opts.projectionMode == ProjectionDirectionMode::Forward);
    const Detail::ProjectedFootprint2D fp =
        Detail::buildProjectedFootprint2D(targetShape, opts.plane, projDir, forwardOnly, 0.4);
    if (!fp.valid) {
        res.errorCode = "ERR_NO_INTERSECTION";
        res.errorMessage = "Target shape has no geometry in the active projection half-space.";
        return finish();
    }

    const Detail::CurveValidationOutput val =
        Detail::validateSketchCurvesCompleteness(fp, opts.curves, forwardOnly, 0.5, 0.05);
    if (!val.validInput) {
        res.errorCode = "ERR_INVALID_INPUT";
        res.errorMessage = val.errorMessage;
        return finish();
    }
    if (opts.checkBoundarySpan && !val.complete) {
        res.errorCode = "ERR_SPLIT_CURVE_INCOMPLETE";
        res.errorMessage = val.errorMessage;
        res.openEndpointLocations3D = val.dangling3D;
        res.openEndpointLocations2D = val.dangling2D;
        return finish();
    }
    if (!val.hasFootprintIntersection) {
        res.errorCode = "ERR_NO_INTERSECTION";
        res.errorMessage = "Projected trim sketch does not intersect target shape.";
        return finish();
    }

    const double wMargin = std::max(50.0, 0.5 * (fp.wMax - fp.wMin) + 25.0);
    const double wStart = forwardOnly ? ((fp.wMin >= -1e-3) ? -1.0 : 0.0) : (fp.wMin - wMargin);
    const double wEnd = fp.wMax + wMargin;
    if (wEnd <= wStart + 1e-3) {
        res.errorCode = "ERR_NO_INTERSECTION";
        res.errorMessage = "Target shape does not extend into Forward projection range.";
        return finish();
    }

    TopTools_MapOfShape origTargetEdges;
    for (TopExp_Explorer eExp(targetShape, TopAbs_EDGE); eExp.More(); eExp.Next()) {
        origTargetEdges.Add(eExp.Current());
    }

    bool allClosed = true;
    for (const auto& c : val.cleanedCurves) {
        if (!c.closed) { allClosed = false; break; }
    }

    try {
        TopTools_MapOfShape targetOrigOrModFaces;
        TopTools_MapOfShape sectionEdges;
        std::vector<TopoDS_Shape> keptPieces;
        int discarded = 0;

        if (allClosed) {
            std::vector<SketchCurve2D> activeCurves = val.cleanedCurves;
            bool keepInside = (opts.trimAction == TrimActionMode::KeepSelected);
            bool pickedSpecificLoops = false;

            if (!opts.selectionPoints3D.empty()) {
                std::unordered_set<size_t> pickedLoopIndices;
                int insideVotes = 0;
                for (const auto& pt3 : opts.selectionPoints3D) {
                    Eigen::Vector2d uv;
                    double w = 0.0;
                    if (!Detail::projectWorldPointAlongDir(opts.plane, projDir, pt3, uv, w)) continue;
                    if (Detail::isPointInsideClosedCurves2D(uv, val.cleanedCurves)) {
                        insideVotes++;
                    }
                    for (size_t ci = 0; ci < val.cleanedCurves.size(); ++ci) {
                        if (Detail::isPointInsideSingleCurve2D(uv, val.cleanedCurves[ci])) {
                            pickedLoopIndices.insert(ci);
                        }
                    }
                }
                if (!pickedLoopIndices.empty() && val.cleanedCurves.size() > 1ULL) {
                    activeCurves.clear();
                    for (size_t ci = 0; ci < val.cleanedCurves.size(); ++ci) {
                        if (pickedLoopIndices.count(ci) > 0ULL) activeCurves.push_back(val.cleanedCurves[ci]);
                    }
                    keepInside = (opts.trimAction == TrimActionMode::KeepSelected);
                    pickedSpecificLoops = true;
                } else {
                    const bool selectedInside = (insideVotes * 2 >= static_cast<int>(opts.selectionPoints3D.size()));
                    keepInside = (opts.trimAction == TrimActionMode::KeepSelected) ? selectedInside : !selectedInside;
                }
            }

            if (!val.hasBoundaryCrossing) {
                if (keepInside) {
                    res.errorCode = "ERR_NO_INTERSECTION";
                    res.errorMessage = "Closed trim sketch encloses target shape without intersecting its boundary.";
                } else {
                    res.errorCode = "ERR_EMPTY_RESULT";
                    res.errorMessage = "Closed trim sketch removes all geometry of target shape.";
                }
                return finish();
            }

            TopoDS_Shape prism;
            if (!Detail::buildClosedLoopsPrism(activeCurves, opts.plane, projDir,
                                               wStart, wEnd, prism, res.errorMessage)) {
                res.errorCode = "ERR_BOOLEAN_FAILED";
                return finish();
            }

            TopoDS_Shape rawOut;
            if (keepInside) {
                BRepAlgoAPI_Common common(targetShape, prism);
                common.SetNonDestructive(Standard_True);
                common.SetRunParallel(Standard_True);
                common.SetFuzzyValue(opts.fuzzyTolMm);
                common.Build();
                if (!common.IsDone() || common.Shape().IsNull()) {
                    res.errorCode = "ERR_BOOLEAN_FAILED";
                    res.errorMessage = "BRepAlgoAPI_Common failed during closed-loop trim.";
                    return finish();
                }
                rawOut = common.Shape();
                targetOrigOrModFaces = Detail::collectSurvivingTargetFaces(targetShape, nullptr, common);
                for (TopTools_ListIteratorOfListOfShape it(common.SectionEdges()); it.More(); it.Next()) {
                    sectionEdges.Add(it.Value());
                }
            } else {
                BRepAlgoAPI_Cut cut(targetShape, prism);
                cut.SetNonDestructive(Standard_True);
                cut.SetRunParallel(Standard_True);
                cut.SetFuzzyValue(opts.fuzzyTolMm);
                cut.Build();
                if (!cut.IsDone() || cut.Shape().IsNull()) {
                    res.errorCode = "ERR_BOOLEAN_FAILED";
                    res.errorMessage = "BRepAlgoAPI_Cut failed during closed-loop trim.";
                    return finish();
                }
                rawOut = cut.Shape();
                targetOrigOrModFaces = Detail::collectSurvivingTargetFaces(targetShape, nullptr, cut);
                for (TopTools_ListIteratorOfListOfShape it(cut.SectionEdges()); it.More(); it.Next()) {
                    sectionEdges.Add(it.Value());
                }
            }

            const TopTools_MapOfShape noBlock;
            auto pieces = Detail::extractPiecesFromShape(rawOut, res.isSolid, noBlock, opts.fuzzyTolMm);
            std::vector<TopoDS_Shape> validPieces;
            for (auto& piece : pieces) {
                const auto st = Detail::computeShapeGeometryStats(piece, res.isSolid);
                if (st.surfaceAreaMm2 < opts.minSliverAreaMm2 || (res.isSolid && st.volumeMm3 < 1e-4)) {
                    res.filteredSliverCount++;
                    continue;
                }
                validPieces.push_back(piece);
            }

            if (sectionEdges.IsEmpty() && !validPieces.empty()) {
                const auto inStats = Detail::computeShapeGeometryStats(targetShape, res.isSolid);
                double keptArea = 0.0;
                for (const auto& vp : validPieces) {
                    keptArea += Detail::computeShapeGeometryStats(vp, res.isSolid).surfaceAreaMm2;
                }
                if (std::abs(keptArea - inStats.surfaceAreaMm2) <= 1e-3 * std::max(1.0, inStats.surfaceAreaMm2)) {
                    res.errorCode = "ERR_NO_INTERSECTION";
                    res.errorMessage = "Closed trim sketch did not intersect target shape.";
                    return finish();
                }
            }

            if (!opts.selectionPoints3D.empty() && validPieces.size() > 1ULL &&
                (opts.trimAction == TrimActionMode::KeepSelected || pickedSpecificLoops)) {
                std::unordered_set<int> chosen;
                for (const auto& pt3 : opts.selectionPoints3D) {
                    const int idx = Detail::findClosestPieceIndex(validPieces, pt3);
                    if (idx >= 0) chosen.insert(idx);
                }
                for (size_t i = 0; i < validPieces.size(); ++i) {
                    if (chosen.count(static_cast<int>(i)) > 0ULL) keptPieces.push_back(validPieces[i]);
                    else discarded++;
                }
                discarded = std::max(discarded, 1);
            } else {
                keptPieces = std::move(validPieces);
                discarded = 1;
            }
        } else {
            TopoDS_Shape sheet;
            if (!Detail::buildOpenCurvesCuttingSheet(val.cleanedCurves, fp, wStart, wEnd, sheet, res.errorMessage)) {
                res.errorCode = "ERR_BOOLEAN_FAILED";
                return finish();
            }

            BRepAlgoAPI_Splitter splitter;
            TopTools_ListOfShape args, tools;
            args.Append(targetShape);
            tools.Append(sheet);
            splitter.SetArguments(args);
            splitter.SetTools(tools);
            splitter.SetNonDestructive(Standard_True);
            splitter.SetRunParallel(Standard_True);
            splitter.SetFuzzyValue(opts.fuzzyTolMm);
            splitter.Build();
            if (!splitter.IsDone() || splitter.Shape().IsNull()) {
                res.errorCode = "ERR_BOOLEAN_FAILED";
                res.errorMessage = "BRepAlgoAPI_Splitter failed during open-curve trim.";
                return finish();
            }

            targetOrigOrModFaces = Detail::collectSurvivingTargetFaces(targetShape, nullptr, splitter);
            for (TopTools_ListIteratorOfListOfShape it(splitter.SectionEdges()); it.More(); it.Next()) {
                sectionEdges.Add(it.Value());
            }

            auto rawPieces = Detail::extractPiecesFromShape(splitter.Shape(), res.isSolid, sectionEdges, opts.fuzzyTolMm);
            std::vector<TopoDS_Shape> validPieces;
            for (auto& piece : rawPieces) {
                const auto st = Detail::computeShapeGeometryStats(piece, res.isSolid);
                if (st.surfaceAreaMm2 < opts.minSliverAreaMm2 || (res.isSolid && st.volumeMm3 < 1e-4)) {
                    res.filteredSliverCount++;
                    continue;
                }
                validPieces.push_back(piece);
            }
            if (validPieces.size() < 2ULL) {
                res.errorCode = "ERR_NO_INTERSECTION";
                res.errorMessage = "Open trim curve did not partition target shape into multiple regions.";
                return finish();
            }

            std::unordered_set<int> selectedIdx;
            if (!opts.selectionPoints3D.empty()) {
                for (const auto& pt3 : opts.selectionPoints3D) {
                    const int idx = Detail::findClosestPieceIndex(validPieces, pt3);
                    if (idx >= 0) selectedIdx.insert(idx);
                }
            } else {
                const SketchCurve2D* refOpen = &val.cleanedCurves.front();
                for (const auto& c : val.cleanedCurves) {
                    if (!c.closed) { refOpen = &c; break; }
                }
                for (size_t i = 0; i < validPieces.size(); ++i) {
                    const auto st = Detail::computeShapeGeometryStats(validPieces[i], res.isSolid);
                    const Eigen::Vector3d samplePt = Detail::pickInteriorPointOnShape(validPieces[i], st.centroid);
                    Eigen::Vector2d uv;
                    double w = 0.0;
                    Detail::projectWorldPointAlongDir(opts.plane, projDir, samplePt, uv, w);
                    const double side = Detail::signedSideOfOpenCurve2D(uv, *refOpen);
                    if ((side >= 0.0) == opts.keepSidePositive2D) {
                        selectedIdx.insert(static_cast<int>(i));
                    }
                }
            }

            for (size_t i = 0; i < validPieces.size(); ++i) {
                const bool isSel = (selectedIdx.count(static_cast<int>(i)) > 0ULL);
                const bool keep = (opts.trimAction == TrimActionMode::KeepSelected) ? isSel : !isSel;
                if (keep) keptPieces.push_back(validPieces[i]);
                else discarded++;
            }
        }

        if (keptPieces.empty()) {
            res.errorCode = "ERR_EMPTY_RESULT";
            res.errorMessage = "Trim removed all geometry (zero kept pieces remaining).";
            return finish();
        }

        TopoDS_Shape combined = Detail::combineShapes(keptPieces);
        BRepLib::BuildCurves3d(combined, 1e-6);
        res.isBRepValid = Detail::validateOrFixShape(
            combined, res.isSolid, opts.fuzzyTolMm, &targetOrigOrModFaces, &sectionEdges);
        Detail::simplifyRedundantEdgeKnots(combined, 1e-7, &origTargetEdges);

        res.cutBoundaryEdges = Detail::collectCutBoundaryEdges(
            combined, res.isSolid, targetOrigOrModFaces, sectionEdges);

        res.resultShape = combined;
        res.outputFaceCount = SurfaceBRepOps::countFaces(combined);
        res.keptPieceCount = static_cast<int>(keptPieces.size());
        res.discardedPieceCount = discarded;
        res.ok = res.isBRepValid && res.outputFaceCount > 0;
        if (!res.ok) {
            res.errorCode = "ERR_BREP_INVALID";
            res.errorMessage = "Trim result failed BRepCheck_Analyzer validation.";
        }
    } catch (const Standard_Failure& ex) {
        res.errorCode = "ERR_OCCT_EXCEPTION";
        res.errorMessage = std::string("OCCT Standard_Failure during trim: ") +
                           (ex.GetMessageString() ? ex.GetMessageString() : "unknown");
    }
    return finish();
}

std::vector<uint64_t> OcctSurfaceTrimSplitOps::matchPanelUids(
    const std::vector<PanelSignature>& previousPanels,
    const std::vector<PanelSignature>& newPanels,
    uint64_t nextUidSeed)
{
    return Detail::matchPanelUidsHungarian(previousPanels, newPanels, nextUidSeed);
}

} // namespace TubeCAD::SurfaceBRep
