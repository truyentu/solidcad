// libs/TubeCAD.Workspace/src/WebSceneSurfaceTessellator.cpp
// Layer 2 headless TCMS v1 Surface/Sub-D entity styling & crease/heatmap/keep-out 3D overlays (ZERO VTK/QtGui).
#include "WebSceneSurfaceTessellator.h"
#include "WorkspaceSurfaceDomainOps.h"

#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Features/SplitPanelsFeature.h>
#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Features/SurfaceTrimFeature.h>
#include <TubeCAD/SubDCore/KeepOutClearanceEngine.h>
#include <TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_TangentialDeflection.hxx>
#include <GeomAbs_CurveType.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>

namespace TubeCAD::Workspace::detail {

namespace {

constexpr std::uint32_t kEntityFlagSurfaceSubD = 32U;
constexpr std::uint32_t kEntityFlagSurfaceShell = 64U;

constexpr std::uint32_t kEdgeFlagSurfaceCrease = 16U;
constexpr std::uint32_t kEdgeFlagSurfaceKeepOut = 32U;
constexpr std::uint32_t kEdgeFlagSurfaceHeatmap = 64U;
constexpr std::uint32_t kEdgeFlagSurface3DCurve = 128U;

constexpr std::uint32_t kColorSubDSolidTeal = 0x14B8A6FFU;
constexpr std::uint32_t kColorSurfaceShellCyan = 0x06B6D4FFU;
constexpr std::uint32_t kColorFlatPadEmerald = 0x10B981FFU;
constexpr std::uint32_t kColorFlangeAmber = 0xF59E0BFFU;

bool isSurfaceFeature(const Model::IFeature* f) noexcept
{
    return dynamic_cast<const Model::SubDSurfaceFeature*>(f) != nullptr ||
           dynamic_cast<const Model::SurfaceTrimFeature*>(f) != nullptr ||
           dynamic_cast<const Model::SplitPanelsFeature*>(f) != nullptr;
}

void pushSegment(const Eigen::Vector3d& a,
                 const Eigen::Vector3d& b,
                 std::uint32_t edgeSlotIdx,
                 TcmsEdgeSlotRecord& es,
                 std::vector<float>& ioSegPositions,
                 std::vector<std::uint32_t>& ioSegToEdgeSlot,
                 SceneBoundsAccumulator* outBounds)
{
    if (!a.allFinite() || !b.allFinite()) return;
    const float ax = static_cast<float>(a.x()), ay = static_cast<float>(a.y()), az = static_cast<float>(a.z());
    const float bx = static_cast<float>(b.x()), by = static_cast<float>(b.y()), bz = static_cast<float>(b.z());
    ioSegPositions.insert(ioSegPositions.end(), {ax, ay, az, bx, by, bz});
    ioSegToEdgeSlot.push_back(edgeSlotIdx);
    ++es.segmentCount;
    es.lengthMm += static_cast<float>((b - a).norm());
    if (outBounds) {
        outBounds->expand(ax, ay, az);
        outBounds->expand(bx, by, bz);
    }
}

void pushBoxWireframe(const Eigen::Vector3d& mn,
                      const Eigen::Vector3d& mx,
                      std::uint32_t edgeSlotIdx,
                      TcmsEdgeSlotRecord& es,
                      std::vector<float>& ioSegPositions,
                      std::vector<std::uint32_t>& ioSegToEdgeSlot,
                      SceneBoundsAccumulator* outBounds)
{
    const Eigen::Vector3d c[8] = {
        {mn.x(), mn.y(), mn.z()}, {mx.x(), mn.y(), mn.z()},
        {mx.x(), mx.y(), mn.z()}, {mn.x(), mx.y(), mn.z()},
        {mn.x(), mn.y(), mx.z()}, {mx.x(), mn.y(), mx.z()},
        {mx.x(), mx.y(), mx.z()}, {mn.x(), mx.y(), mx.z()}
    };
    static constexpr int edges[12][2] = {
        {0, 1}, {1, 2}, {2, 3}, {3, 0},
        {4, 5}, {5, 6}, {6, 7}, {7, 4},
        {0, 4}, {1, 5}, {2, 6}, {3, 7}
    };
    for (const auto& e : edges) {
        pushSegment(c[e[0]], c[e[1]], edgeSlotIdx, es, ioSegPositions, ioSegToEdgeSlot, outBounds);
    }
}

void pushMarkerCross(const Eigen::Vector3d& p,
                     double halfLenMm,
                     std::uint32_t edgeSlotIdx,
                     TcmsEdgeSlotRecord& es,
                     std::vector<float>& ioSegPositions,
                     std::vector<std::uint32_t>& ioSegToEdgeSlot,
                     SceneBoundsAccumulator* outBounds)
{
    pushSegment(p - Eigen::Vector3d(halfLenMm, 0, 0), p + Eigen::Vector3d(halfLenMm, 0, 0),
                edgeSlotIdx, es, ioSegPositions, ioSegToEdgeSlot, outBounds);
    pushSegment(p - Eigen::Vector3d(0, halfLenMm, 0), p + Eigen::Vector3d(0, halfLenMm, 0),
                edgeSlotIdx, es, ioSegPositions, ioSegToEdgeSlot, outBounds);
    pushSegment(p - Eigen::Vector3d(0, 0, halfLenMm), p + Eigen::Vector3d(0, 0, halfLenMm),
                edgeSlotIdx, es, ioSegPositions, ioSegToEdgeSlot, outBounds);
}

} // namespace

void adjustSurfaceTessDeflection(const CadWorkspaceDocument* ws,
                                 const BodyWingedGraph& graph,
                                 double& ioLinDefl,
                                 double& ioAngDefl)
{
    if (!ws || graph.isTubeMember || graph.isSheetMetal || graph.faces.size() < 24ULL) return;
    const auto& doc = ws->partDocument();
    const auto* body = doc.bodyRegistry().findBody(static_cast<int>(graph.objectId));
    if (!body) return;
    const bool isSurf = (body->kind == Model::BodyKind::SurfaceShell) ||
                        isSurfaceFeature(doc.feature(body->sourceFeatureId)) ||
                        isSurfaceFeature(doc.feature(body->lastFeatureId));
    if (!isSurf) return;
    ioLinDefl = std::max(ioLinDefl, 0.35);
    ioAngDefl = std::max(ioAngDefl, 0.35);
}

void applySurfaceEntityStyling(const CadWorkspaceDocument& ws,
                               std::vector<TcmsEntityRecord>& ioEntityRecs,
                               std::vector<TcmsFaceSlotRecord>& ioFaceSlots)
{
    const auto& doc = ws.partDocument();
    const auto& reg = doc.bodyRegistry();
    for (auto& er : ioEntityRecs) {
        // Skip Tube / SheetMetal / Ghost entities
        if ((er.entityFlags & (1U | 4U | 8U | 16U)) != 0U) continue;
        const auto* body = reg.findBody(er.objectId);
        if (!body) continue;

        const bool isShell = (body->kind == Model::BodyKind::SurfaceShell);
        const bool isSurf = isShell ||
                            isSurfaceFeature(doc.feature(body->sourceFeatureId)) ||
                            isSurfaceFeature(doc.feature(body->lastFeatureId));
        if (!isSurf) continue;

        er.entityFlags |= kEntityFlagSurfaceSubD;
        if (isShell) er.entityFlags |= kEntityFlagSurfaceShell;

        const std::uint32_t baseCol = isShell ? kColorSurfaceShellCyan : kColorSubDSolidTeal;
        const std::uint32_t endSlot = std::min<std::uint32_t>(
            static_cast<std::uint32_t>(ioFaceSlots.size()), er.firstFaceSlot + er.faceSlotCount);
        for (std::uint32_t s = er.firstFaceSlot; s < endSlot; ++s) {
            const auto role = static_cast<Model::TopoRole>(ioFaceSlots[s].topoRoleEnum);
            if (role == Model::TopoRole::SubDFlatPad) {
                ioFaceSlots[s].rgba8Color = kColorFlatPadEmerald;
            } else if (role == Model::TopoRole::SubDFlange) {
                ioFaceSlots[s].rgba8Color = kColorFlangeAmber;
            } else {
                ioFaceSlots[s].rgba8Color = baseCol;
            }
        }
    }
}

void appendSurfaceTcmsOverlayEdges(const CadWorkspaceDocument& ws,
                                   StringPoolBuilder& strPool,
                                   const std::vector<TcmsEntityRecord>& entityRecs,
                                   std::vector<TcmsEdgeSlotRecord>& ioEdgeSlots,
                                   std::vector<float>& ioSegPositions,
                                   std::vector<std::uint32_t>& ioSegToEdgeSlot,
                                   SceneBoundsAccumulator* outBounds)
{
    if (entityRecs.empty()) return;
    const auto& doc = ws.partDocument();
    const auto& reg = doc.bodyRegistry();

    // Map sourceFeatureId -> first matching TCMS entityIndex
    std::unordered_map<int, std::uint32_t> featToEntityIdx;
    for (std::uint32_t ei = 0U; ei < static_cast<std::uint32_t>(entityRecs.size()); ++ei) {
        if ((entityRecs[ei].entityFlags & (1U | 4U | 8U | 16U)) != 0U) continue;
        if (const auto* body = reg.findBody(entityRecs[ei].objectId)) {
            featToEntityIdx.emplace(body->sourceFeatureId, ei);
            featToEntityIdx.emplace(body->lastFeatureId, ei);
        }
    }

    for (const auto* f : doc.features()) {
        const auto* subd = dynamic_cast<const Model::SubDSurfaceFeature*>(f);
        if (!subd || subd->isSuppressed() || doc.isFeatureRolledBack(subd->id()) || subd->cage().empty()) continue;

        auto itEnt = featToEntityIdx.find(subd->id());
        const std::uint32_t entIdx = (itEnt != featToEntityIdx.end()) ? itEnt->second : 0U;
        const SubDCore::SubDCage cage = effectiveSubDCageForQuery(*subd);
        const auto& verts = cage.vertices();

        // 1. Sharp / Semi-Sharp Crease Edges overlay (bit4 = 16U)
        if (!cage.edgeCreases().empty()) {
            const auto slotIdx = static_cast<std::uint32_t>(ioEdgeSlots.size());
            TcmsEdgeSlotRecord es{};
            es.handleStrId = strPool.intern(QStringLiteral("SURF%1.CREASE").arg(subd->id()));
            es.entityIndex = entIdx;
            es.curveTypeEnum = 1U;
            es.firstSegment = static_cast<std::uint32_t>(ioSegToEdgeSlot.size());
            es.edgeFlags = kEdgeFlagSurfaceCrease;
            for (const auto& kv : cage.edgeCreases()) {
                if (kv.second <= 1e-4) continue;
                const auto ep = SubDCore::SubDCage::unpackEdgeKey(kv.first);
                if (ep.first < 0 || ep.second < 0 ||
                    static_cast<size_t>(ep.first) >= verts.size() ||
                    static_cast<size_t>(ep.second) >= verts.size()) continue;
                pushSegment(verts[static_cast<size_t>(ep.first)], verts[static_cast<size_t>(ep.second)],
                            slotIdx, es, ioSegPositions, ioSegToEdgeSlot, outBounds);
            }
            if (es.segmentCount > 0U) ioEdgeSlots.push_back(es);
        }

        // 2. Keep-Out violation markers & 4-Wheel Arch envelope bounds overlay (bit5 = 32U)
        if (!subd->keepOutRefs().empty() || subd->wheelArchParams().has_value()) {
            double defMinClr = 15.0;
            std::vector<SubDCore::WheelArchEnvelope> waEnvs;
            const auto sources = collectSurfaceKeepOutSources(ws, *subd, defMinClr, waEnvs);
            const auto slotIdx = static_cast<std::uint32_t>(ioEdgeSlots.size());
            TcmsEdgeSlotRecord es{};
            es.handleStrId = strPool.intern(QStringLiteral("SURF%1.KEEPOUT").arg(subd->id()));
            es.entityIndex = entIdx;
            es.curveTypeEnum = 1U;
            es.firstSegment = static_cast<std::uint32_t>(ioSegToEdgeSlot.size());
            es.edgeFlags = kEdgeFlagSurfaceKeepOut;

            for (const auto& env : waEnvs) {
                if (env.mesh.vertices.empty()) continue;
                Eigen::Vector3d mn = env.mesh.vertices.front(), mx = env.mesh.vertices.front();
                for (const auto& p : env.mesh.vertices) { mn = mn.cwiseMin(p); mx = mx.cwiseMax(p); }
                pushBoxWireframe(mn, mx, slotIdx, es, ioSegPositions, ioSegToEdgeSlot, outBounds);
            }
            if (!sources.empty() || !waEnvs.empty()) {
                SubDCore::KeepOutClearanceEngine eng;
                if (eng.buildUnifiedBvh(sources, waEnvs)) {
                    SubDCore::KeepOutQueryOptions qOpts;
                    qOpts.minClearanceMm = defMinClr;
                    qOpts.includeThickness = subd->thickenEnabled() && !subd->keepOpenShell();
                    qOpts.inwardThicknessMm = qOpts.includeThickness ? subd->thickenOptions().thicknessMm : 0.0;
                    const auto qRes = eng.queryClearance(cage, qOpts);
                    for (int vi : qRes.violatingVertices) {
                        if (vi >= 0 && static_cast<size_t>(vi) < verts.size()) {
                            pushMarkerCross(verts[static_cast<size_t>(vi)], 4.0, slotIdx, es,
                                            ioSegPositions, ioSegToEdgeSlot, outBounds);
                        }
                    }
                }
            }
            if (es.segmentCount > 0U) ioEdgeSlots.push_back(es);
        }

        // 3. Deviation Heatmap overlay against raw scan BVH when loaded (bit6 = 64U)
        if (ws.scanBvh() && !ws.scanBvh()->empty()) {
            const auto slotIdx = static_cast<std::uint32_t>(ioEdgeSlots.size());
            TcmsEdgeSlotRecord es{};
            es.handleStrId = strPool.intern(QStringLiteral("SURF%1.HEATMAP").arg(subd->id()));
            es.entityIndex = entIdx;
            es.curveTypeEnum = 1U;
            es.firstSegment = static_cast<std::uint32_t>(ioSegToEdgeSlot.size());
            es.edgeFlags = kEdgeFlagSurfaceHeatmap;
            const auto& tr = ws.scanState().transform;
            const size_t step = std::max<size_t>(1ULL, verts.size() / 64ULL);
            for (size_t vi = 0; vi < verts.size(); vi += step) {
                const Eigen::Vector3d rawPt = tr.worldToRaw(verts[vi]);
                Scan::ClosestPointHit hit;
                if (!ws.scanBvh()->closestPoint(rawPt, hit)) continue;
                const Eigen::Vector3d worldHit = tr.rawToWorld(hit.position);
                if ((worldHit - verts[vi]).norm() > 0.25) {
                    pushSegment(verts[vi], worldHit, slotIdx, es, ioSegPositions, ioSegToEdgeSlot, outBounds);
                }
            }
            if (es.segmentCount > 0U) ioEdgeSlots.push_back(es);
        }
    }

    // 4. Wave 2 Native Path A SubD3DCurveFeature C2 3D Curve overlay (bit7 = 128U)
    for (const auto* f : doc.features()) {
        const auto* crv = dynamic_cast<const Model::SubD3DCurveFeature*>(f);
        if (!crv || crv->isSuppressed() || doc.isFeatureRolledBack(crv->id()) || !crv->isValid() || crv->wire().IsNull()) {
            continue;
        }
        std::uint32_t entIdx = 0U;
        if (const auto* src = crv->sourceFeature()) {
            const auto itEnt = featToEntityIdx.find(src->id());
            if (itEnt != featToEntityIdx.end()) entIdx = itEnt->second;
        }
        const auto slotIdx = static_cast<std::uint32_t>(ioEdgeSlots.size());
        TcmsEdgeSlotRecord es{};
        es.handleStrId = strPool.intern(QStringLiteral("CURVE3D_%1").arg(crv->id()));
        es.entityIndex = entIdx;
        es.curveTypeEnum = 3U; // BSplineCurve
        es.firstSegment = static_cast<std::uint32_t>(ioSegToEdgeSlot.size());
        es.edgeFlags = kEdgeFlagSurface3DCurve | (crv->isClosed() ? 1U : 0U);
        try {
            for (TopExp_Explorer eExp(crv->wire(), TopAbs_EDGE); eExp.More(); eExp.Next()) {
                const TopoDS_Edge edge = TopoDS::Edge(eExp.Current());
                if (edge.IsNull() || BRep_Tool::Degenerated(edge)) continue;
                BRepAdaptor_Curve adapt(edge);
                const double u0 = adapt.FirstParameter(), u1 = adapt.LastParameter();
                if (!std::isfinite(u0) || !std::isfinite(u1) || std::abs(u1 - u0) <= 1e-9) continue;
                std::vector<Eigen::Vector3d> pts;
                if (adapt.GetType() == GeomAbs_Line) {
                    const gp_Pnt p0 = adapt.Value(u0), p1 = adapt.Value(u1);
                    pts.emplace_back(p0.X(), p0.Y(), p0.Z());
                    pts.emplace_back(p1.X(), p1.Y(), p1.Z());
                } else {
                    GCPnts_TangentialDeflection disc(adapt, 0.06, 0.25, 2);
                    if (disc.NbPoints() >= 2) {
                        pts.reserve(static_cast<std::size_t>(disc.NbPoints()));
                        for (int k = 1; k <= disc.NbPoints(); ++k) {
                            const gp_Pnt p = disc.Value(k);
                            pts.emplace_back(p.X(), p.Y(), p.Z());
                        }
                    } else {
                        for (int k = 0; k <= 16; ++k) {
                            const gp_Pnt p = adapt.Value(u0 + (u1 - u0) * (static_cast<double>(k) / 16.0));
                            pts.emplace_back(p.X(), p.Y(), p.Z());
                        }
                    }
                }
                for (std::size_t k = 1; k < pts.size(); ++k) {
                    pushSegment(pts[k - 1], pts[k], slotIdx, es, ioSegPositions, ioSegToEdgeSlot, outBounds);
                }
            }
        } catch (const Standard_Failure&) {
            // Keep partial segments if any were valid; invalid wire skipped cleanly.
        }
        if (es.segmentCount > 0U) ioEdgeSlots.push_back(es);
    }
}

} // namespace TubeCAD::Workspace::detail
