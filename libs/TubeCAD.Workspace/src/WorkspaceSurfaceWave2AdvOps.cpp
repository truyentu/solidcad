// libs/TubeCAD.Workspace/src/WorkspaceSurfaceWave2AdvOps.cpp
// Layer 2 reversible Surface/Sub-D Wave 2 domain ops 8..11 (G2 Match, 3D Curve, Power Shell 5.0, Dimension-Driven Sub-D).
#include "WorkspaceSurfaceWave2Ops.h"
#include "WorkspaceSurfaceDomainOps.h"

#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SubDCore/SubDDimensionSolver.h>
#include <TubeCAD/SubDCore/SubDPowerShellOps.h>
#include <TubeCAD/SurfaceBRep/OcctCadG2CurvatureMatcher.h>
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp_Face.hxx>
#include <BRep_Tool.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_ListIteratorOfListOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Pnt.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace TubeCAD::Workspace::detail {

namespace {

SubDCore::RimProfile parseW2RimProfile(const QString& s)
{
    if (s.compare(QLatin1String("Rounded"), Qt::CaseInsensitive) == 0) return SubDCore::RimProfile::Rounded;
    if (s.compare(QLatin1String("Flat"), Qt::CaseInsensitive) == 0) return SubDCore::RimProfile::Flat;
    return SubDCore::RimProfile::SoftBevel;
}

std::vector<SubDCore::EdgePair> autoPickConnectedCageChain(const SubDCore::SubDCage& cage, bool preferCrease)
{
    std::unordered_map<int, std::vector<int>> adj;
    auto addEdge = [&](int a, int b) { adj[a].push_back(b); adj[b].push_back(a); };
    if (preferCrease && !cage.edgeCreases().empty()) {
        for (const auto& kv : cage.edgeCreases()) {
            if (kv.second >= 1.0) {
                const auto ep = SubDCore::SubDCage::unpackEdgeKey(kv.first);
                addEdge(ep.first, ep.second);
            }
        }
    }
    if (adj.empty()) {
        for (const auto& kv : cage.buildEdgeMap()) {
            if (kv.second.incidentFaces.size() == 1ULL) addEdge(kv.second.v0, kv.second.v1);
        }
    }
    if (adj.empty() && !cage.faces().empty()) {
        const auto& f0 = cage.faces().front();
        for (size_t i = 0; i < f0.size(); ++i) addEdge(f0[i], f0[(i + 1) % f0.size()]);
    }
    if (adj.empty()) return {};

    std::vector<int> verts;
    verts.reserve(adj.size());
    for (auto& kv : adj) {
        std::sort(kv.second.begin(), kv.second.end());
        kv.second.erase(std::unique(kv.second.begin(), kv.second.end()), kv.second.end());
        verts.push_back(kv.first);
    }
    std::sort(verts.begin(), verts.end());

    // Deterministic start vertex across MSVC/Emscripten:
    // 1) Open chain -> smallest degree-1 endpoint.
    // 2) Closed loop -> smallest smooth non-corner vertex (avoids sharp-corner MakePipeShell seam), else smallest vertex.
    int startV = -1;
    for (int v : verts) {
        if (adj[v].size() == 1ULL) { startV = v; break; }
    }
    if (startV < 0) {
        const auto& pts = cage.vertices();
        for (int v : verts) {
            const auto& nbs = adj[v];
            if (nbs.size() != 2ULL || v < 0 || static_cast<size_t>(v) >= pts.size()) continue;
            const int n0 = nbs[0], n1 = nbs[1];
            if (n0 < 0 || n1 < 0 || static_cast<size_t>(n0) >= pts.size() || static_cast<size_t>(n1) >= pts.size()) continue;
            if (cage.edgeCrease(v, n0) >= SubDCore::SubDCage::kHardCreaseSharpness ||
                cage.edgeCrease(v, n1) >= SubDCore::SubDCage::kHardCreaseSharpness) continue;
            const Eigen::Vector3d d0 = pts[static_cast<size_t>(n0)] - pts[static_cast<size_t>(v)];
            const Eigen::Vector3d d1 = pts[static_cast<size_t>(n1)] - pts[static_cast<size_t>(v)];
            const double l0 = d0.norm(), l1 = d1.norm();
            if (l0 > 1e-9 && l1 > 1e-9 && (d0.dot(d1) / (l0 * l1)) <= -0.7) {
                startV = v;
                break;
            }
        }
        if (startV < 0) startV = verts.front();
    }
    std::vector<SubDCore::EdgePair> chain;
    std::unordered_set<uint64_t> used;
    int cur = startV;
    for (size_t guard = 0; guard < 512; ++guard) {
        int nextV = -1;
        for (int nb : adj[cur]) {
            if (!used.count(SubDCore::SubDCage::makeEdgeKey(cur, nb))) { nextV = nb; break; }
        }
        if (nextV < 0) break;
        used.insert(SubDCore::SubDCage::makeEdgeKey(cur, nextV));
        chain.emplace_back(cur, nextV);
        cur = nextV;
        if (cur == startV) break;
    }
    return chain;
}

bool resolveG2TargetEdgeAndFace(const CadWorkspaceDocument& ws,
                                const Model::IFeature* targetFeat,
                                const QString& edgeHandle,
                                const QString& faceHandle,
                                const SubDCore::SubDCage& cage,
                                const std::vector<int>& borderVerts,
                                TopoDS_Edge& outEdge,
                                TopoDS_Face& outFace)
{
    if (!edgeHandle.isEmpty() || !faceHandle.isEmpty()) {
        std::vector<EntityShapeLookup> lookups;
        const auto topo = BRepTopologyExtractor::extractWithShapeLookup(ws, lookups);
        for (size_t ei = 0; ei < topo.entities.size() && ei < lookups.size(); ++ei) {
            if (!edgeHandle.isEmpty() && outEdge.IsNull()) {
                for (size_t k = 0; k < topo.entities[ei].edges.size() && k < lookups[ei].orderedEdges.size(); ++k) {
                    if (topo.entities[ei].edges[k].id.compare(edgeHandle, Qt::CaseInsensitive) == 0) {
                        outEdge = lookups[ei].orderedEdges[k];
                        break;
                    }
                }
            }
            if (!faceHandle.isEmpty() && outFace.IsNull()) {
                for (size_t k = 0; k < topo.entities[ei].faces.size() && k < lookups[ei].orderedFaces.size(); ++k) {
                    if (topo.entities[ei].faces[k].id.compare(faceHandle, Qt::CaseInsensitive) == 0) {
                        outFace = lookups[ei].orderedFaces[k];
                        break;
                    }
                }
            }
        }
    }
    if (!targetFeat || !targetFeat->hasShape()) return !outEdge.IsNull() && !outFace.IsNull();

    try {
        TopTools_IndexedDataMapOfShapeListOfShape e2f;
        TopExp::MapShapesAndAncestors(targetFeat->shape(), TopAbs_EDGE, TopAbs_FACE, e2f);
        if (outEdge.IsNull()) {
            double bestCost = std::numeric_limits<double>::infinity();
            for (int i = 1; i <= e2f.Extent(); ++i) {
                const TopoDS_Edge e = TopoDS::Edge(e2f.FindKey(i));
                if (e.IsNull() || BRep_Tool::Degenerated(e)) continue;
                BRepAdaptor_Curve crv(e);
                const double u0 = crv.FirstParameter(), u1 = crv.LastParameter();
                if (!std::isfinite(u0) || !std::isfinite(u1) || std::abs(u1 - u0) <= 1e-7) continue;
                std::vector<Eigen::Vector3d> ePts;
                for (int s = 0; s <= 12; ++s) {
                    const gp_Pnt gp = crv.Value(u0 + (u1 - u0) * (static_cast<double>(s) / 12.0));
                    ePts.emplace_back(gp.X(), gp.Y(), gp.Z());
                }
                double sumD = 0.0;
                for (int vi : borderVerts) {
                    if (vi < 0 || static_cast<size_t>(vi) >= cage.vertexCount()) continue;
                    double minD = std::numeric_limits<double>::infinity();
                    for (const auto& ep : ePts) minD = std::min(minD, (cage.vertices()[static_cast<size_t>(vi)] - ep).norm());
                    sumD += minD;
                }
                if (sumD < bestCost) { bestCost = sumD; outEdge = e; }
            }
        }
        if (outFace.IsNull() && !outEdge.IsNull() && e2f.Contains(outEdge)) {
            Eigen::Vector3d subdN = Eigen::Vector3d::Zero();
            std::unordered_set<int> bSet(borderVerts.begin(), borderVerts.end());
            const auto& vs = cage.vertices();
            for (const auto& fc : cage.faces()) {
                if (fc.size() < 3ULL) continue;
                bool touches = false;
                for (int vi : fc) if (bSet.count(vi)) { touches = true; break; }
                if (!touches) continue;
                const Eigen::Vector3d fn = (vs[static_cast<size_t>(fc[1])] - vs[static_cast<size_t>(fc[0])])
                    .cross(vs[static_cast<size_t>(fc[2])] - vs[static_cast<size_t>(fc[0])]);
                if (fn.norm() > 1e-9) subdN += fn.normalized();
            }
            const bool hasSubdN = subdN.norm() > 1e-6;
            if (hasSubdN) subdN.normalize();

            double bestScore = -1.0;
            const TopTools_ListOfShape& adjFaces = e2f.FindFromKey(outEdge);
            for (TopTools_ListIteratorOfListOfShape it(adjFaces); it.More(); it.Next()) {
                const TopoDS_Face f = TopoDS::Face(it.Value());
                const bool nonPlanar = (BRepAdaptor_Surface(f, Standard_False).GetType() != GeomAbs_Plane);
                double score = nonPlanar ? 2.0 : 0.0;
                if (hasSubdN) {
                    BRepGProp_Face bf(f);
                    double u0 = 0, u1 = 0, v0 = 0, v1 = 0;
                    bf.Bounds(u0, u1, v0, v1);
                    gp_Pnt p; gp_Vec n;
                    bf.Normal(0.5 * (u0 + u1), 0.5 * (v0 + v1), p, n);
                    if (n.Magnitude() > 1e-9) {
                        Eigen::Vector3d cn(n.X(), n.Y(), n.Z());
                        score += std::abs(cn.normalized().dot(subdN));
                    }
                }
                if (outFace.IsNull() || score > bestScore) { bestScore = score; outFace = f; }
            }
        }
    } catch (const Standard_Failure&) {
        return false;
    }
    return !outEdge.IsNull() && !outFace.IsNull();
}

} // namespace

bool executeSurfaceWave2AdvDomainOp(CadWorkspaceDocument& ws,
                                    const QString& domainTypeId,
                                    const QString& name,
                                    Model::ParamBag& bag,
                                    std::vector<int>& outCreatedPartFeatureIds,
                                    QString* errorOut,
                                    bool& outHandled)
{
    outHandled = true;
    auto& doc = ws.partDocument();

    // 8. surface.subd_g2_match (SF-28)
    if (domainTypeId == QLatin1String("surface.subd_g2_match")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.subd_g2_match: SubDSurfaceFeature not found."); return false; }
        auto* targetFeat = resolveSurfaceTargetFeature(doc, bag, QStringLiteral("targetFeatureId"));
        if (targetFeat && targetFeat->isDirty()) doc.recompute();

        std::vector<int> borderVerts = bag.objectListOr(QStringLiteral("borderVertices"));
        if (borderVerts.empty()) {
            for (const auto& ep : autoPickConnectedCageChain(sf->cage(), false)) {
                if (borderVerts.empty()) borderVerts.push_back(ep.first);
                borderVerts.push_back(ep.second);
            }
        }
        TopoDS_Edge tEdge;
        TopoDS_Face tFace;
        if (!resolveG2TargetEdgeAndFace(ws, targetFeat, bag.stringOr(QStringLiteral("targetEdgeHandle")),
                                        bag.stringOr(QStringLiteral("targetFaceHandle")), sf->cage(), borderVerts, tEdge, tFace)) {
            if (errorOut) *errorOut = QStringLiteral("ERR_G2_INVALID_INPUT: Could not resolve target CAD edge/face.");
            return false;
        }
        SurfaceBRep::CadG2MatchOptions opts;
        opts.g0TolMm = bag.lengthOr(QStringLiteral("g0TolMm"), 0.05);
        opts.g1TolDeg = bag.angleOr(QStringLiteral("g1TolDeg"), 0.5);
        opts.g2RelTol = bag.lengthOr(QStringLiteral("g2RelTol"), 0.05);
        opts.g2AbsTolInvMm = bag.lengthOr(QStringLiteral("g2AbsTolInvMm"), 0.002);
        opts.samplesPerEdge = std::clamp(bag.intOr(QStringLiteral("samplesPerEdge"), 5), 3, 11);
        opts.maxIterations = std::clamp(bag.intOr(QStringLiteral("maxIterations"), 24), 1, 60);
        opts.flipTangent = bag.boolOr(QStringLiteral("flipTangent"), false);
        opts.respectPinned = bag.boolOr(QStringLiteral("respectPinned"), true);

        const auto res = SurfaceBRep::OcctCadG2CurvatureMatcher::matchBoundaryG2(sf->cage(), borderVerts, tEdge, tFace, opts);
        if (!res.ok) {
            if (errorOut) *errorOut = QString::fromStdString(res.diagnosticCode + ": " + res.errorMessage);
            return false;
        }
        sf->setCage(res.matchedCage);
        doc.markDirty(sf->id());
        bag.setLength(QStringLiteral("maxG0ErrorMm"), res.maxG0ErrorMm);
        bag.setAngle(QStringLiteral("maxG1AngleDeg"), res.maxG1AngleDeg);
        bag.setLength(QStringLiteral("maxG2RelError"), res.maxG2RelError);
        return true;
    }

    // 9. surface.subd_3d_curve (SF-28)
    if (domainTypeId == QLatin1String("surface.subd_3d_curve")) {
        auto* sf = resolveSubDFeature(doc, bag, bag.contains(QStringLiteral("sourceFeatureId"))
                                                   ? QStringLiteral("sourceFeatureId") : QStringLiteral("featureId"));
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("ERR_SUBD_CURVE_MISSING_SOURCE: SubDSurfaceFeature not found."); return false; }
        const bool useActiveLod = bag.boolOr(QStringLiteral("useActiveLodCage"), false);
        std::vector<SubDCore::EdgePair> edges = parseWave2EdgePairsJson(bag.stringOr(QStringLiteral("edgesJson")));
        if (edges.empty()) {
            const bool preferCrease = bag.stringOr(QStringLiteral("selectionMode")).compare(QLatin1String("Crease"), Qt::CaseInsensitive) == 0;
            const SubDCore::SubDCage srcCage = useActiveLod ? sf->evaluatedSurfaceCage() : sf->evaluatedBaseCage();
            edges = autoPickConnectedCageChain(srcCage, preferCrease);
        }
        SurfaceBRep::SubD3DCurveExtractOptions eo;
        eo.samplesPerEdge = std::clamp(bag.intOr(QStringLiteral("samplesPerEdge"), 9), 5, 33);
        eo.approxTolMm = bag.lengthOr(QStringLiteral("approxTolMm"), 0.005);
        eo.maxAllowedDeviationMm = bag.lengthOr(QStringLiteral("maxAllowedDeviationMm"), 0.01);
        eo.hardCreaseThreshold = bag.lengthOr(QStringLiteral("hardCreaseThreshold"), SubDCore::SubDCage::kHardCreaseSharpness);
        eo.sharpBreakDeg = bag.angleOr(QStringLiteral("sharpBreakDeg"), 35.0);

        auto crv = std::make_unique<Model::SubD3DCurveFeature>(doc.nextObjectId());
        crv->setName(name.isEmpty() ? QStringLiteral("SubD3DCurve") : name);
        crv->setSourceFeature(sf);
        crv->setSelectedEdges(edges);
        crv->setExtractOptions(eo);
        crv->setUseActiveLodCage(useActiveLod);
        const int fid = crv->id();
        Model::SubD3DCurveFeature* rawPtr = crv.get();
        doc.addFeature(std::move(crv));
        doc.recompute();
        if (!rawPtr->isValid()) {
            const QString diag = rawPtr->diagnosticCode() + QStringLiteral(": ") + rawPtr->errorMessage();
            (void)doc.detachFeatureForUndo(fid);
            doc.recompute();
            if (errorOut) *errorOut = diag;
            return false;
        }
        outCreatedPartFeatureIds.push_back(fid);
        bag.setInt(QStringLiteral("assignedFeatureId"), fid);
        return true;
    }

    // 10. surface.subd_power_shell (SF-31)
    if (domainTypeId == QLatin1String("surface.subd_power_shell")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.subd_power_shell: SubDSurfaceFeature not found."); return false; }
        const bool enabled = bag.boolOr(QStringLiteral("enabled"), true);
        if (!enabled) {
            sf->setPowerShellOptions(std::nullopt, false);
            doc.markDirty(sf->id());
            return true;
        }
        std::unordered_map<int, double> faceRegs;
        if (!parseWave2IntDoubleMapJson(bag.stringOr(QStringLiteral("faceRegionsJson")), faceRegs)) {
            if (errorOut) *errorOut = QStringLiteral("ERR_POWERSHELL_INVALID_THICKNESS_MAP: Invalid faceRegionsJson.");
            return false;
        }
        if (!faceRegs.empty()) {
            auto& mc = sf->mutableCage();
            for (const auto& kv : faceRegs) {
                if (kv.first >= 0 && static_cast<size_t>(kv.first) < mc.faceCount()) {
                    mc.setFaceBoundaryGroup(kv.first, SubDCore::SubDCage::packFaceGroup(SubDCore::SubDCage::kSkinOuter, static_cast<int>(kv.second)));
                }
            }
        }
        SubDCore::PowerShellOptions ps = sf->wave2Ext().powerShellOptions.value_or(SubDCore::PowerShellOptions{});
        ps.baseOptions = sf->thickenOptions();
        ps.baseOptions.thicknessMm = bag.lengthOr(QStringLiteral("thicknessMm"), 2.5);
        ps.baseOptions.inward = bag.boolOr(QStringLiteral("inward"), true);
        ps.baseOptions.rimProfile = parseW2RimProfile(bag.stringOr(QStringLiteral("rimProfile"), QStringLiteral("SoftBevel")));
        ps.baseOptions.moldClearanceOffsetMm = bag.lengthOr(QStringLiteral("moldClearanceOffsetMm"), 0.0);
        ps.baseOptions.clampWarnRatio = bag.lengthOr(QStringLiteral("clampWarnRatio"), 0.70);
        if (!parseWave2IntDoubleMapJson(bag.stringOr(QStringLiteral("regionThicknessJson")), ps.regionThicknessMm) ||
            !parseWave2IntDoubleMapJson(bag.stringOr(QStringLiteral("faceThicknessJson")), ps.faceThicknessMm)) {
            if (errorOut) *errorOut = QStringLiteral("ERR_POWERSHELL_INVALID_THICKNESS_MAP: Invalid region/face thickness JSON.");
            return false;
        }
        ps.openFaceIndices = bag.objectListOr(QStringLiteral("openFaceIndices"));
        ps.maxTransitionSlopeMmPerEdge = bag.lengthOr(QStringLiteral("maxTransitionSlopeMmPerEdge"), 0.50);
        ps.enableLocalPinchRelief = bag.boolOr(QStringLiteral("enableLocalPinchRelief"), true);
        ps.maxPinchReliefPasses = std::clamp(bag.intOr(QStringLiteral("maxPinchReliefPasses"), 6), 0, 32);

        sf->setKeepOpenShell(false);
        sf->setPowerShellOptions(ps, true);
        auto co = sf->convertOptions();
        applyWave2ConvertPreset(bag.stringOr(QStringLiteral("preset"), QStringLiteral("Normal")), co);
        sf->setConvertOptions(co);
        doc.recompute();
        if (!sf->isValid()) {
            if (errorOut) *errorOut = sf->diagnosticCode() + QStringLiteral(": ") + sf->errorMessage();
            return false;
        }
        return true;
    }

    // 11. surface.subd_dimension_solve (SF-31)
    if (domainTypeId == QLatin1String("surface.subd_dimension_solve")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.subd_dimension_solve: SubDSurfaceFeature not found."); return false; }
        const bool enabled = bag.boolOr(QStringLiteral("enabled"), true);
        if (!enabled) {
            sf->setDimensionConstraints({}, false);
            doc.markDirty(sf->id());
            return true;
        }
        std::vector<SubDCore::SubDDimensionConstraint> constraints;
        if (!parseWave2DimConstraintsJson(bag.stringOr(QStringLiteral("constraintsJson")), constraints, errorOut)) return false;

        SubDCore::SubDCage testCage = sf->cage();
        for (int vi : bag.objectListOr(QStringLiteral("pinVertices"))) testCage.setVertexPinned(vi, true);
        SubDCore::SubDDimensionSolveOptions dOpts;
        dOpts.maxIterations = std::clamp(bag.intOr(QStringLiteral("maxIterations"), 30), 1, 100);
        dOpts.distTolMm = bag.lengthOr(QStringLiteral("distTolMm"), 0.01);
        dOpts.angleTolDeg = bag.angleOr(QStringLiteral("angleTolDeg"), 0.05);
        dOpts.wLaplacian = bag.lengthOr(QStringLiteral("wLaplacian"), 1e-2);
        dOpts.wAnchor = bag.lengthOr(QStringLiteral("wAnchor"), 1e-4);
        dOpts.lmDamping = bag.lengthOr(QStringLiteral("lmDamping"), 1e-5);
        dOpts.respectPinned = bag.boolOr(QStringLiteral("respectPinned"), true);
        if (sf->symmetryPlane().has_value()) { dOpts.useSymmetryPlane = true; dOpts.symmetryPlane = *sf->symmetryPlane(); }

        const auto solveRes = SubDCore::SubDDimensionSolver::solve(testCage, constraints, dOpts);
        if (!solveRes.ok) {
            if (errorOut) *errorOut = QString::fromStdString(solveRes.diagnosticCode + ": " + solveRes.errorMessage);
            return false;
        }
        if (bag.boolOr(QStringLiteral("bakeIntoCage"), false)) {
            sf->setCage(solveRes.solvedCage);
            sf->setDimensionConstraints({}, false);
        } else {
            if (!bag.objectListOr(QStringLiteral("pinVertices")).empty()) sf->setCage(testCage);
            auto w2 = sf->wave2Ext();
            w2.dimensionConstraints = std::move(constraints);
            w2.dimensionSolveOptions = dOpts;
            w2.dimensionsEnabled = !w2.dimensionConstraints.empty();
            sf->setWave2Ext(w2);
        }
        doc.markDirty(sf->id());
        bag.setLength(QStringLiteral("maxDistResidualMm"), solveRes.maxDistResidualMm);
        bag.setAngle(QStringLiteral("maxAngleResidualDeg"), solveRes.maxAngleResidualDeg);
        return true;
    }

    outHandled = false;
    return false;
}

} // namespace TubeCAD::Workspace::detail
