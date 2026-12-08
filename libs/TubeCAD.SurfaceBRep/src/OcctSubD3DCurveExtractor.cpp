// libs/TubeCAD.SurfaceBRep/src/OcctSubD3DCurveExtractor.cpp
// Layer 2 headless OCCT Sub-D Edge Chain -> C2 Cubic B-Spline TopoDS_Wire extractor (SF-28, GB-SF-W2-09).
// STRICT LAYER PURITY: ZERO Qt, ZERO VTK, EIGEN_MPL2_ONLY.

#include <TubeCAD/SurfaceBRep/OcctSubD3DCurveExtractor.h>
#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <GeomAPI_PointsToBSpline.hxx>
#include <GeomAPI_ProjectPointOnCurve.hxx>
#include <GeomAbs_Shape.hxx>
#include <Geom_BSplineCurve.hxx>
#include <Standard_Failure.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace TubeCAD::SurfaceBRep {

namespace {

struct SampledEdgeData {
    int vStart = -1;
    int vEnd = -1;
    std::vector<Eigen::Vector3d> fitPts;    // nSamp points from vStart to vEnd
    std::vector<Eigen::Vector3d> densePts;  // 2*nSamp - 1 points for out-of-sample deviation check
    Eigen::Vector3d startTangent = Eigen::Vector3d::UnitX();
    Eigen::Vector3d endTangent = Eigen::Vector3d::UnitX();
};

bool orderConnectedEdgeChain(const std::vector<SubDCore::EdgePair>& uniqueEdges,
                             std::vector<SubDCore::EdgePair>& outOrdered,
                             bool& outClosed,
                             std::string& outCode,
                             std::string& outErr)
{
    outOrdered.clear();
    outClosed = false;
    std::unordered_map<int, std::vector<int>> adj;
    for (const auto& ep : uniqueEdges) {
        adj[ep.first].push_back(ep.second);
        adj[ep.second].push_back(ep.first);
    }

    std::vector<int> endpoints;
    for (auto& [v, nbrs] : adj) {
        std::sort(nbrs.begin(), nbrs.end());
        if (nbrs.size() > 2ULL) {
            outCode = "ERR_SUBD_CURVE_BRANCHING_EDGES";
            outErr = "Selected Sub-D edges branch at a vertex (degree > 2).";
            return false;
        }
        if (nbrs.size() == 1ULL) endpoints.push_back(v);
    }
    if (endpoints.size() != 0ULL && endpoints.size() != 2ULL) {
        outCode = "ERR_SUBD_CURVE_DISCONNECTED";
        outErr = "Selected Sub-D edges do not form a single connected chain or loop.";
        return false;
    }

    int startV = -1;
    int prevV = -1;
    int curV = -1;
    if (endpoints.size() == 2ULL) {
        std::sort(endpoints.begin(), endpoints.end());
        // Preserve input start vertex if it is an endpoint; otherwise deterministic smallest endpoint
        startV = (uniqueEdges.front().first == endpoints[0] || uniqueEdges.front().first == endpoints[1])
            ? uniqueEdges.front().first
            : endpoints.front();
        curV = startV;
    } else {
        outClosed = true;
        startV = uniqueEdges.front().first;
        curV = startV;
    }

    std::unordered_set<uint64_t> used;
    while (used.size() < uniqueEdges.size()) {
        int nextV = -1;
        for (int cand : adj[curV]) {
            const uint64_t k = SubDCore::SubDCage::makeEdgeKey(curV, cand);
            if (used.count(k) != 0ULL) continue;
            if (cand != prevV || adj[curV].size() == 1ULL) {
                nextV = cand;
                break;
            }
        }
        if (nextV < 0) {
            outCode = "ERR_SUBD_CURVE_DISCONNECTED";
            outErr = "Selected Sub-D edges contain disconnected components.";
            return false;
        }
        used.insert(SubDCore::SubDCage::makeEdgeKey(curV, nextV));
        outOrdered.emplace_back(curV, nextV);
        prevV = curV;
        curV = nextV;
    }
    if (outClosed && curV != startV) {
        outCode = "ERR_SUBD_CURVE_DISCONNECTED";
        outErr = "Closed Sub-D edge loop did not return to start vertex.";
        return false;
    }
    return true;
}

bool findIncidentQuadEdge(const SubDCore::SubDCage& cage,
                          const std::vector<int>& incidentFaces,
                          int va, int vb,
                          int& outFaceIdx, int& outLocalEdge, bool& outReversed)
{
    for (int fi : incidentFaces) {
        if (fi < 0 || static_cast<size_t>(fi) >= cage.faceCount()) continue;
        const auto& fv = cage.faces()[static_cast<size_t>(fi)];
        if (fv.size() != 4ULL) continue;
        for (int e = 0; e < 4; ++e) {
            const int e0 = fv[static_cast<size_t>(e)];
            const int e1 = fv[static_cast<size_t>((e + 1) & 3)];
            if (e0 == va && e1 == vb) { outFaceIdx = fi; outLocalEdge = e; outReversed = false; return true; }
            if (e0 == vb && e1 == va) { outFaceIdx = fi; outLocalEdge = e; outReversed = true; return true; }
        }
    }
    return false;
}

std::pair<double, double> edgeParamToUv(int localEdge, double t) noexcept
{
    if (localEdge == 0) return {t, 0.0};
    if (localEdge == 1) return {1.0, t};
    if (localEdge == 2) return {1.0 - t, 1.0};
    return {0.0, 1.0 - t};
}

double measureMaxDeviation(const Handle(Geom_BSplineCurve)& curve,
                           const std::vector<Eigen::Vector3d>& densePts)
{
    double maxDev = 0.0;
    for (const auto& p : densePts) {
        const gp_Pnt gp(p.x(), p.y(), p.z());
        GeomAPI_ProjectPointOnCurve proj(gp, curve);
        if (proj.NbPoints() > 0) {
            maxDev = std::max(maxDev, proj.LowerDistance());
        } else {
            const double d0 = gp.Distance(curve->StartPoint());
            const double d1 = gp.Distance(curve->EndPoint());
            maxDev = std::max(maxDev, std::min(d0, d1));
        }
    }
    return maxDev;
}

Handle(Geom_BSplineCurve) fitC2CubicBSpline(const std::vector<Eigen::Vector3d>& pts,
                                            const std::vector<Eigen::Vector3d>& densePts,
                                            bool periodicClosed,
                                            double approxTolMm,
                                            double maxAllowedDevMm,
                                            double& outDevMm)
{
    outDevMm = 0.0;
    if (pts.size() < 2ULL) return Handle(Geom_BSplineCurve)();

    try {
        if (periodicClosed) {
            const int n = static_cast<int>(pts.size());
            if (n < 3) return Handle(Geom_BSplineCurve)();
            Handle(TColgp_HArray1OfPnt) hArr = new TColgp_HArray1OfPnt(1, n);
            for (int i = 0; i < n; ++i) {
                hArr->SetValue(i + 1, gp_Pnt(pts[static_cast<size_t>(i)].x(),
                                             pts[static_cast<size_t>(i)].y(),
                                             pts[static_cast<size_t>(i)].z()));
            }
            GeomAPI_Interpolate interp(hArr, Standard_True, 1e-6);
            interp.Perform();
            if (!interp.IsDone()) return Handle(Geom_BSplineCurve)();
            Handle(Geom_BSplineCurve) crv = interp.Curve();
            if (crv.IsNull()) return crv;
            outDevMm = measureMaxDeviation(crv, densePts);
            return crv;
        }

        const int n = static_cast<int>(pts.size());
        TColgp_Array1OfPnt arr(1, n);
        for (int i = 0; i < n; ++i) {
            arr.SetValue(i + 1, gp_Pnt(pts[static_cast<size_t>(i)].x(),
                                       pts[static_cast<size_t>(i)].y(),
                                       pts[static_cast<size_t>(i)].z()));
        }
        const gp_Pnt exactStart = arr.Value(1);
        const gp_Pnt exactEnd = arr.Value(n);

        Handle(Geom_BSplineCurve) bestCurve;
        double bestDev = 1e9;
        if (n >= 4) {
            GeomAPI_PointsToBSpline approx(arr, 3, 3, GeomAbs_C2, std::max(1e-4, approxTolMm));
            if (approx.IsDone()) {
                Handle(Geom_BSplineCurve) crv = approx.Curve();
                if (!crv.IsNull() && crv->NbPoles() >= 2) {
                    crv->SetPole(1, exactStart);
                    crv->SetPole(crv->NbPoles(), exactEnd);
                    const double dev = measureMaxDeviation(crv, densePts);
                    if (dev <= maxAllowedDevMm) {
                        outDevMm = dev;
                        return crv;
                    }
                    bestCurve = crv;
                    bestDev = dev;
                }
            }
        }

        // Exact C2 cubic B-Spline interpolation fallback (guarantees exact endpoints & <= 0.01 mm tracking)
        Handle(TColgp_HArray1OfPnt) hArr = new TColgp_HArray1OfPnt(1, n);
        for (int i = 0; i < n; ++i) hArr->SetValue(i + 1, arr.Value(i + 1));
        GeomAPI_Interpolate interp(hArr, Standard_False, 1e-6);
        interp.Perform();
        if (interp.IsDone() && !interp.Curve().IsNull()) {
            Handle(Geom_BSplineCurve) crv = interp.Curve();
            const double dev = measureMaxDeviation(crv, densePts);
            if (dev < bestDev) {
                outDevMm = dev;
                return crv;
            }
        }
        outDevMm = bestDev;
        return bestCurve;
    } catch (const Standard_Failure&) {
        return Handle(Geom_BSplineCurve)();
    }
}

} // namespace

SubD3DCurveExtractResult OcctSubD3DCurveExtractor::extract(
    const SubDCore::SubDCage& cage,
    const std::vector<SubDCore::EdgePair>& edges,
    const SubD3DCurveExtractOptions& opts)
{
    SubD3DCurveExtractResult res;
    SubDCore::CageTopologyStats stats{};
    if (!cage.validate(stats, &res.errorMessage)) {
        res.diagnosticCode = "ERR_SUBD_CURVE_INVALID_INPUT";
        return res;
    }
    if (edges.empty()) {
        res.diagnosticCode = "ERR_SUBD_CURVE_INVALID_INPUT";
        res.errorMessage = "Edge list for 3D curve extraction is empty.";
        return res;
    }

    const int nV = static_cast<int>(cage.vertexCount());
    const auto edgeMap = cage.buildEdgeMap();
    std::vector<SubDCore::EdgePair> uniqueEdges;
    std::unordered_set<uint64_t> seenKeys;
    for (const auto& ep : edges) {
        if (ep.first < 0 || ep.first >= nV || ep.second < 0 || ep.second >= nV || ep.first == ep.second) {
            res.diagnosticCode = "ERR_SUBD_CURVE_INVALID_INPUT";
            res.errorMessage = "Selected edge contains out-of-range or degenerate vertex index.";
            return res;
        }
        const uint64_t key = SubDCore::SubDCage::makeEdgeKey(ep.first, ep.second);
        if (edgeMap.find(key) == edgeMap.end()) {
            res.diagnosticCode = "ERR_SUBD_CURVE_INVALID_INPUT";
            res.errorMessage = "Selected edge does not exist in Sub-D control cage.";
            return res;
        }
        if (seenKeys.insert(key).second) uniqueEdges.push_back(ep);
    }

    if (!orderConnectedEdgeChain(uniqueEdges, res.orderedEdges, res.isClosed, res.diagnosticCode, res.errorMessage)) {
        return res;
    }

    SubDCore::OpenSubdivEvaluator eval;
    SubDCore::PatchExportOptions pOpts{std::clamp(opts.maxIsolationLevel, 1, 6), true, opts.boundaryMode};
    if (!eval.initialize(cage, pOpts, &res.errorMessage)) {
        res.diagnosticCode = "ERR_SUBD_CURVE_EVAL_FAILED";
        return res;
    }

    const int nSamp = std::clamp(opts.samplesPerEdge, 5, 33);
    const int nDense = 2 * nSamp - 1;
    std::vector<SampledEdgeData> sampledEdges(res.orderedEdges.size());
    for (size_t ei = 0; ei < res.orderedEdges.size(); ++ei) {
        const auto [va, vb] = res.orderedEdges[ei];
        const auto& inc = edgeMap.at(SubDCore::SubDCage::makeEdgeKey(va, vb));
        int fi = -1, localE = 0;
        bool rev = false;
        if (!findIncidentQuadEdge(cage, inc.incidentFaces, va, vb, fi, localE, rev)) {
            res.diagnosticCode = "ERR_SUBD_CURVE_NONQUAD_EDGE";
            res.errorMessage = "Edge has no incident quad face for Bfr limit evaluation.";
            return res;
        }
        std::vector<std::pair<double, double>> uvs;
        uvs.reserve(static_cast<size_t>(nDense));
        for (int s = 0; s < nDense; ++s) {
            const double frac = static_cast<double>(s) / static_cast<double>(nDense - 1);
            uvs.push_back(edgeParamToUv(localE, rev ? (1.0 - frac) : frac));
        }
        std::vector<SubDCore::LimitSample> ls;
        if (!eval.evaluateBfrFaceBatch(fi, uvs, ls, false) || ls.size() != static_cast<size_t>(nDense)) {
            res.diagnosticCode = "ERR_SUBD_CURVE_EVAL_FAILED";
            res.errorMessage = "OpenSubdivEvaluator::evaluateBfrFaceBatch failed on Sub-D edge.";
            return res;
        }
        auto& se = sampledEdges[ei];
        se.vStart = va;
        se.vEnd = vb;
        se.densePts.reserve(static_cast<size_t>(nDense));
        se.fitPts.reserve(static_cast<size_t>(nSamp));
        for (int s = 0; s < nDense; ++s) {
            se.densePts.push_back(ls[static_cast<size_t>(s)].pos);
            if ((s & 1) == 0) se.fitPts.push_back(ls[static_cast<size_t>(s)].pos);
        }
        const Eigen::Vector3d dStart = se.densePts[1] - se.densePts[0];
        const Eigen::Vector3d dEnd = se.densePts[static_cast<size_t>(nDense - 1)] - se.densePts[static_cast<size_t>(nDense - 2)];
        if (dStart.norm() > 1e-12) se.startTangent = dStart.normalized();
        if (dEnd.norm() > 1e-12) se.endTangent = dEnd.normalized();
    }

    // Build incident-edge map per vertex to detect hard-crease corners & transverse creases
    std::vector<std::vector<uint64_t>> vertIncidentKeys(static_cast<size_t>(nV));
    for (const auto& [ek, inc] : edgeMap) {
        vertIncidentKeys[static_cast<size_t>(inc.v0)].push_back(ek);
        vertIncidentKeys[static_cast<size_t>(inc.v1)].push_back(ek);
    }
    const auto valences = cage.computeVertexValences();
    const auto bdyMask = cage.computeBoundaryVertexMask();
    const double hardThresh = opts.hardCreaseThreshold - 1e-6;
    const double cosBreak = std::cos(std::clamp(opts.sharpBreakDeg, 1.0, 179.0) * 3.14159265358979323846 / 180.0);

    auto isHardCornerJunction = [&](size_t prevEdgeIdx, size_t nextEdgeIdx) -> bool {
        const auto& ePrev = sampledEdges[prevEdgeIdx];
        const auto& eNext = sampledEdges[nextEdgeIdx];
        const int v = ePrev.vEnd;
        if (ePrev.endTangent.dot(eNext.startTangent) < cosBreak) return true;
        if (opts.boundaryMode == SubDCore::BoundaryInterpolation::EdgeAndCorner &&
            bdyMask[static_cast<size_t>(v)] && valences[static_cast<size_t>(v)] == 2) {
            return true;
        }
        const uint64_t kPrev = SubDCore::SubDCage::makeEdgeKey(ePrev.vStart, ePrev.vEnd);
        const uint64_t kNext = SubDCore::SubDCage::makeEdgeKey(eNext.vStart, eNext.vEnd);
        const bool prevHard = cage.edgeCrease(ePrev.vStart, ePrev.vEnd) >= hardThresh;
        const bool nextHard = cage.edgeCrease(eNext.vStart, eNext.vEnd) >= hardThresh;
        if (prevHard != nextHard) return true;
        int hardCount = 0;
        for (uint64_t ek : vertIncidentKeys[static_cast<size_t>(v)]) {
            const auto [a, b] = SubDCore::SubDCage::unpackEdgeKey(ek);
            if (cage.edgeCrease(a, b) >= hardThresh) {
                ++hardCount;
                if (ek != kPrev && ek != kNext) return true; // Transverse hard crease meeting chain
            }
        }
        return hardCount >= 3;
    };

    const size_t nEdges = sampledEdges.size();
    std::vector<size_t> splitBeforeEdgeIdx;
    for (size_t i = 1; i < nEdges; ++i) {
        if (isHardCornerJunction(i - 1ULL, i)) splitBeforeEdgeIdx.push_back(i);
    }
    if (res.isClosed && isHardCornerJunction(nEdges - 1ULL, 0ULL)) {
        splitBeforeEdgeIdx.insert(splitBeforeEdgeIdx.begin(), 0ULL);
    }

    for (size_t idx : splitBeforeEdgeIdx) {
        res.sharpCornerVertexIndices.push_back(sampledEdges[idx].vStart);
        res.sharpCornerPoints3D.push_back(sampledEdges[idx].fitPts.front());
    }

    // Partition ordered edges into smooth spans
    std::vector<std::vector<size_t>> spans;
    const bool singleSmoothClosedLoop = res.isClosed && splitBeforeEdgeIdx.empty();
    if (singleSmoothClosedLoop) {
        std::vector<size_t> all(nEdges);
        for (size_t i = 0; i < nEdges; ++i) all[i] = i;
        spans.push_back(std::move(all));
    } else if (!res.isClosed) {
        size_t curStart = 0;
        for (size_t sp : splitBeforeEdgeIdx) {
            std::vector<size_t> seg;
            for (size_t i = curStart; i < sp; ++i) seg.push_back(i);
            if (!seg.empty()) spans.push_back(std::move(seg));
            curStart = sp;
        }
        std::vector<size_t> tail;
        for (size_t i = curStart; i < nEdges; ++i) tail.push_back(i);
        if (!tail.empty()) spans.push_back(std::move(tail));
    } else {
        // Closed loop with >= 1 sharp corner: rotate so each span runs corner -> next corner
        for (size_t si = 0; si < splitBeforeEdgeIdx.size(); ++si) {
            const size_t a = splitBeforeEdgeIdx[si];
            const size_t b = splitBeforeEdgeIdx[(si + 1ULL) % splitBeforeEdgeIdx.size()];
            std::vector<size_t> seg;
            size_t cur = a;
            do {
                seg.push_back(cur);
                cur = (cur + 1ULL) % nEdges;
            } while (cur != b);
            spans.push_back(std::move(seg));
        }
    }

    // Build shared junction TopoDS_Vertex objects and C2 cubic B-Spline edges
    try {
        BRepBuilderAPI_MakeWire wireMaker;
        std::vector<TopoDS_Vertex> spanVertices;
        if (!singleSmoothClosedLoop) {
            spanVertices.reserve(spans.size() + 1ULL);
            for (const auto& seg : spans) {
                const auto& p = sampledEdges[seg.front()].fitPts.front();
                spanVertices.push_back(BRepBuilderAPI_MakeVertex(gp_Pnt(p.x(), p.y(), p.z())).Vertex());
            }
            if (res.isClosed) {
                spanVertices.push_back(spanVertices.front());
            } else {
                const auto& pEnd = sampledEdges[spans.back().back()].fitPts.back();
                spanVertices.push_back(BRepBuilderAPI_MakeVertex(gp_Pnt(pEnd.x(), pEnd.y(), pEnd.z())).Vertex());
            }
        }

        double maxDev = 0.0;
        for (size_t si = 0; si < spans.size(); ++si) {
            const auto& seg = spans[si];
            std::vector<Eigen::Vector3d> spanPts;
            std::vector<Eigen::Vector3d> spanDense;
            for (size_t k = 0; k < seg.size(); ++k) {
                const auto& se = sampledEdges[seg[k]];
                const size_t startOff = (k == 0ULL) ? 0ULL : 1ULL;
                for (size_t p = startOff; p < se.fitPts.size(); ++p) spanPts.push_back(se.fitPts[p]);
                for (size_t p = startOff; p < se.densePts.size(); ++p) spanDense.push_back(se.densePts[p]);
            }
            if (singleSmoothClosedLoop && spanPts.size() > 2ULL) {
                spanPts.pop_back(); // Exclude duplicated closing point for periodic GeomAPI_Interpolate
            }

            double segDev = 0.0;
            Handle(Geom_BSplineCurve) crv = fitC2CubicBSpline(
                spanPts, spanDense, singleSmoothClosedLoop, opts.approxTolMm, opts.maxAllowedDeviationMm, segDev);
            if (crv.IsNull()) {
                res.diagnosticCode = "ERR_SUBD_CURVE_FIT_FAILED";
                res.errorMessage = "Failed to fit C2 cubic B-Spline to Sub-D edge span.";
                return res;
            }
            maxDev = std::max(maxDev, segDev);

            BRepBuilderAPI_MakeEdge edgeMaker = singleSmoothClosedLoop
                ? BRepBuilderAPI_MakeEdge(crv)
                : BRepBuilderAPI_MakeEdge(crv, spanVertices[si], spanVertices[si + 1ULL],
                                          crv->FirstParameter(), crv->LastParameter());
            if (!edgeMaker.IsDone()) {
                res.diagnosticCode = "ERR_SUBD_CURVE_WIRE_FAILED";
                res.errorMessage = "BRepBuilderAPI_MakeEdge failed on fitted Sub-D 3D B-Spline.";
                return res;
            }
            wireMaker.Add(edgeMaker.Edge());
            ++res.edgeCount;
        }

        if (!wireMaker.IsDone()) {
            res.diagnosticCode = "ERR_SUBD_CURVE_WIRE_FAILED";
            res.errorMessage = "BRepBuilderAPI_MakeWire failed to assemble Sub-D 3D curve wire.";
            return res;
        }

        res.wire = wireMaker.Wire();
        res.maxDeviationMm = maxDev;
        res.isBRepValid = !res.wire.IsNull() && (BRepCheck_Analyzer(res.wire).IsValid() == Standard_True);
        if (res.isBRepValid) {
            GProp_GProps props;
            BRepGProp::LinearProperties(res.wire, props);
            res.totalLengthMm = std::isfinite(props.Mass()) ? props.Mass() : 0.0;
        }
        res.ok = res.isBRepValid && (res.totalLengthMm > 1e-6) && (res.maxDeviationMm <= opts.maxAllowedDeviationMm);
        if (!res.ok) {
            res.diagnosticCode = (res.maxDeviationMm > opts.maxAllowedDeviationMm)
                ? "ERR_SUBD_CURVE_DEVIATION"
                : "ERR_SUBD_CURVE_WIRE_FAILED";
            res.errorMessage = "Extracted Sub-D 3D curve failed BRepCheck or exceeded deviation tolerance.";
        }
        return res;
    } catch (const Standard_Failure& ex) {
        res.diagnosticCode = "ERR_SUBD_CURVE_OCCT_EXCEPTION";
        res.errorMessage = ex.GetMessageString() ? ex.GetMessageString() : "OCCT exception in Sub-D 3D curve extractor.";
        return res;
    }
}

} // namespace TubeCAD::SurfaceBRep
