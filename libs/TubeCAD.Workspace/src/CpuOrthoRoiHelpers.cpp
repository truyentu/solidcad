// libs/TubeCAD.Workspace/src/CpuOrthoRoiHelpers.cpp
// Internal ROI Crop/Zoom bounds & Set-of-Mark pill placement helpers for CpuOrthoIdShader (Layer 2, 0 QtGui/VTK).
#include "CpuOrthoRoiHelpers.h"
#include "PngAndFontCodec.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace TubeCAD::Workspace::detail {

namespace {

bool pointInsideExpandedBox(const Eigen::Vector3d& p,
                            const Eigen::Vector3d& bMin,
                            const Eigen::Vector3d& bMax,
                            double marginMm = 1.0)
{
    return p.x() >= bMin.x() - marginMm && p.x() <= bMax.x() + marginMm &&
           p.y() >= bMin.y() - marginMm && p.y() <= bMax.y() + marginMm &&
           p.z() >= bMin.z() - marginMm && p.z() <= bMax.z() + marginMm;
}

Eigen::Vector2i findExactVisibleAnchorInTile(const std::vector<int>& buf,
                                             int imgSize,
                                             int tileX0,
                                             int tileY0,
                                             int halfSize,
                                             int targetId,
                                             double meanX,
                                             double meanY)
{
    int bestX = static_cast<int>(std::round(meanX));
    int bestY = static_cast<int>(std::round(meanY));
    double bestD2 = 1e18;
    for (int py = tileY0 + 1; py < tileY0 + halfSize - 1; ++py) {
        for (int px = tileX0 + 1; px < tileX0 + halfSize - 1; ++px) {
            if (buf[static_cast<std::size_t>(py) * imgSize + px] == targetId) {
                const double d2 = (px - meanX) * (px - meanX) + (py - meanY) * (py - meanY);
                if (d2 < bestD2) {
                    bestD2 = d2;
                    bestX = px;
                    bestY = py;
                }
            }
        }
    }
    return {bestX, bestY};
}

} // namespace

double chooseEffectiveDeflectionMm(const OrthoRenderOptions& opts,
                                   const BRepTopologyReport& topo)
{
    double defl = std::max(0.02, opts.linearDeflectionMm);
    if (opts.hasRoiBox) {
        const double diag = (opts.roiMaxMm - opts.roiMinMm).norm();
        if (std::isfinite(diag) && diag > 1e-6) {
            defl = std::min(defl, std::clamp(diag * 0.006, 0.02, defl));
        }
    }
    if (!opts.focusHandles.isEmpty()) {
        double approxExtent = 1e9;
        for (const QString& rawH : opts.focusHandles) {
            const QString h = rawH.trimmed();
            for (const auto& ent : topo.entities) {
                for (const auto& fn : ent.faces) {
                    if (fn.id == h) {
                        approxExtent = std::min(approxExtent, std::max(2.0, 2.5 * std::sqrt(std::max(1e-3, fn.areaMm2))));
                    }
                }
                for (const auto& en : ent.edges) {
                    if (en.id == h) {
                        approxExtent = std::min(approxExtent, std::max(2.0, en.lengthMm));
                    }
                }
            }
        }
        if (approxExtent < 1e8) {
            defl = std::min(defl, std::clamp(approxExtent * 0.008, 0.02, defl));
        } else {
            defl = std::min(defl, 0.05);
        }
    }
    return defl;
}

bool resolveRoiWorldBounds(const OrthoRenderOptions& opts,
                           const std::vector<OrthoRasterTri>& tris,
                           const std::vector<OrthoRasterEdge>& edges,
                           const std::vector<OrthoFaceMeta>& facesMeta,
                           const std::vector<OrthoEntityMeta>& entitiesMeta,
                           Eigen::Vector3d& outMinMm,
                           Eigen::Vector3d& outMaxMm)
{
    if (!opts.hasRoiBox && opts.focusHandles.isEmpty()) return false;

    Eigen::Vector3d rMin = Eigen::Vector3d::Constant(std::numeric_limits<double>::infinity());
    Eigen::Vector3d rMax = Eigen::Vector3d::Constant(-std::numeric_limits<double>::infinity());
    bool anyMatched = false;

    if (opts.hasRoiBox && opts.roiMinMm.allFinite() && opts.roiMaxMm.allFinite()) {
        rMin = opts.roiMinMm.cwiseMin(opts.roiMaxMm);
        rMax = opts.roiMinMm.cwiseMax(opts.roiMaxMm);
        anyMatched = true;
    }

    if (!opts.focusHandles.isEmpty()) {
        std::set<QString> want;
        for (const QString& s : opts.focusHandles) {
            const QString t = s.trimmed();
            if (!t.isEmpty()) want.insert(t);
        }

        for (const auto& tri : tris) {
            bool match = false;
            if (tri.globalFaceIdx >= 0 && static_cast<std::size_t>(tri.globalFaceIdx) < facesMeta.size() &&
                want.count(facesMeta[tri.globalFaceIdx].handle) > 0) {
                match = true;
            }
            if (!match && tri.entityIdx >= 0 && static_cast<std::size_t>(tri.entityIdx) < entitiesMeta.size() &&
                want.count(entitiesMeta[tri.entityIdx].handle) > 0) {
                match = true;
            }
            if (match) {
                rMin = rMin.cwiseMin(tri.v0).cwiseMin(tri.v1).cwiseMin(tri.v2);
                rMax = rMax.cwiseMax(tri.v0).cwiseMax(tri.v1).cwiseMax(tri.v2);
                anyMatched = true;
            }
        }

        for (const auto& re : edges) {
            if (!re.handle.isEmpty() && want.count(re.handle) > 0) {
                for (const auto& p : re.polyline) {
                    rMin = rMin.cwiseMin(p);
                    rMax = rMax.cwiseMax(p);
                    anyMatched = true;
                }
            }
        }
    }

    if (!anyMatched || !rMin.allFinite() || !rMax.allFinite()) return false;

    const Eigen::Vector3d mid = 0.5 * (rMin + rMax);
    Eigen::Vector3d halfExt = 0.5 * (rMax - rMin);
    const double maxHalf = std::max({4.0, halfExt.x(), halfExt.y(), halfExt.z()});
    const double pad = maxHalf * std::clamp(opts.roiPaddingRatio, 0.05, 2.0);
    for (int k = 0; k < 3; ++k) {
        halfExt[k] = std::max(4.0, halfExt[k]) + pad;
    }
    outMinMm = mid - halfExt;
    outMaxMm = mid + halfExt;
    return true;
}

void collectAndPlaceTileSomLabels(
    const QString& viewId,
    int tileX0,
    int tileY0,
    int halfSize,
    int imgSize,
    const OrthoRenderOptions& opts,
    bool roiActive,
    const Eigen::Vector3d& roiMinMm,
    const Eigen::Vector3d& roiMaxMm,
    const std::vector<int>& faceIdBuf,
    const std::vector<int>& entIdBuf,
    const std::vector<OrthoFaceMeta>& facesMeta,
    const std::vector<OrthoEntityMeta>& entitiesMeta,
    const std::map<QString, Eigen::Vector2i>& visibleEdgeAnchor,
    const std::map<QString, Eigen::Vector3d>& edgeMidpointWorld,
    std::vector<std::uint8_t>& rgb,
    CpuOrthoRenderReport& rep)
{
    struct PixelAccum { int count = 0; double sumX = 0.0; double sumY = 0.0; };
    std::vector<PixelAccum> faceStats(facesMeta.size());
    std::vector<PixelAccum> entStats(entitiesMeta.size());

    for (int py = tileY0 + 1; py < tileY0 + halfSize - 1; ++py) {
        for (int px = tileX0 + 1; px < tileX0 + halfSize - 1; ++px) {
            const std::size_t idx = static_cast<std::size_t>(py) * imgSize + px;
            const int fid = faceIdBuf[idx];
            const int eid = entIdBuf[idx];
            if (fid >= 0 && static_cast<std::size_t>(fid) < faceStats.size()) {
                faceStats[fid].count++;
                faceStats[fid].sumX += px;
                faceStats[fid].sumY += py;
            }
            if (eid >= 0 && static_cast<std::size_t>(eid) < entStats.size()) {
                entStats[eid].count++;
                entStats[eid].sumX += px;
                entStats[eid].sumY += py;
            }
        }
    }

    std::set<QString> focusSet;
    for (const QString& fh : opts.focusHandles) {
        if (!fh.trimmed().isEmpty()) focusSet.insert(fh.trimmed());
    }

    const int effMinFacePx = roiActive ? std::min(opts.minVisibleFacePixels, 4) : opts.minVisibleFacePixels;

    struct LabelCand { QString handle; int ax; int ay; bool isTubeOrBody; double priority; };
    std::vector<LabelCand> cands;

    for (std::size_t eid = 0; eid < entitiesMeta.size(); ++eid) {
        if (entStats[eid].count >= effMinFacePx) {
            rep.visibleBodiesByView[viewId].append(entitiesMeta[eid].handle);
            if (entitiesMeta[eid].isTube) {
                const auto anc = findExactVisibleAnchorInTile(
                    entIdBuf, imgSize, tileX0, tileY0, halfSize, static_cast<int>(eid),
                    entStats[eid].sumX / entStats[eid].count,
                    entStats[eid].sumY / entStats[eid].count);
                const double boost = focusSet.count(entitiesMeta[eid].handle) ? 1e9 : 0.0;
                cands.push_back({entitiesMeta[eid].handle, anc.x(), anc.y(), true, 1e8 + boost + entStats[eid].count});
            }
        }
    }

    for (std::size_t fid = 0; fid < facesMeta.size(); ++fid) {
        if (facesMeta[fid].entityIdx >= 0 && entitiesMeta[facesMeta[fid].entityIdx].isTube) continue;
        const bool isFocused = focusSet.count(facesMeta[fid].handle) > 0;
        const int reqPx = isFocused ? std::min(effMinFacePx, 2) : effMinFacePx;
        if (faceStats[fid].count >= reqPx) {
            rep.visibleFacesByView[viewId].append(facesMeta[fid].handle);
            const auto anc = findExactVisibleAnchorInTile(
                faceIdBuf, imgSize, tileX0, tileY0, halfSize, static_cast<int>(fid),
                faceStats[fid].sumX / faceStats[fid].count,
                faceStats[fid].sumY / faceStats[fid].count);
            double prio = 1e5 + faceStats[fid].count;
            if (isFocused) prio += 1e9;
            else if (roiActive && pointInsideExpandedBox(facesMeta[fid].centroidMm, roiMinMm, roiMaxMm)) prio += 5e6;
            cands.push_back({facesMeta[fid].handle, anc.x(), anc.y(), false, prio});
        } else {
            rep.occludedFacesByView[viewId].append(facesMeta[fid].handle);
        }
    }

    if (opts.includeEdgeLabels) {
        for (const auto& [eh, anc] : visibleEdgeAnchor) {
            if (eh.startsWith(QLatin1String("T"))) continue;
            double prio = 100.0;
            if (focusSet.count(eh) > 0) prio += 1e9;
            else if (roiActive) {
                auto mit = edgeMidpointWorld.find(eh);
                if (mit != edgeMidpointWorld.end() && pointInsideExpandedBox(mit->second, roiMinMm, roiMaxMm)) {
                    prio += 2e6;
                }
            }
            cands.push_back({eh, anc.x(), anc.y(), false, prio});
        }
    }

    if (!opts.drawSomLabels) return;

    std::sort(cands.begin(), cands.end(),
              [](const LabelCand& a, const LabelCand& b) { return a.priority > b.priority; });

    std::vector<PlacedSomLabel> tilePlaced;
    static constexpr int kOffsets[17][2] = {
        {0, 0}, {14, -18}, {-14, -18}, {14, 18}, {-14, 18},
        {28, 0}, {-28, 0}, {0, -24}, {0, 24},
        {34, -30}, {-34, -30}, {34, 30}, {-34, 30},
        {48, -16}, {-48, -16}, {48, 16}, {-48, 16}
    };

    for (const auto& c : cands) {
        if (static_cast<int>(tilePlaced.size()) >= opts.maxLabelsPerTile) break;
        int pw = 0, ph = 0;
        measureSomPillText(c.handle, pw, ph);

        for (const auto& off : kOffsets) {
            const int rx = std::clamp(c.ax + off[0] - pw / 2, tileX0 + 4, tileX0 + halfSize - pw - 4);
            const int ry = std::clamp(c.ay + off[1] - ph / 2, tileY0 + 16, tileY0 + halfSize - ph - 4);
            bool overlaps = false;
            for (const auto& ex : tilePlaced) {
                const bool disj = (rx + pw + 2 <= ex.rectX) ||
                                  (ex.rectX + ex.rectW + 2 <= rx) ||
                                  (ry + ph + 2 <= ex.rectY) ||
                                  (ex.rectY + ex.rectH + 2 <= ry);
                if (!disj) { overlaps = true; break; }
            }
            if (!overlaps) {
                PlacedSomLabel lbl{c.handle, viewId, c.ax, c.ay, rx, ry, pw, ph};
                tilePlaced.push_back(lbl);
                rep.placedLabels.push_back(lbl);
                drawSomPillRgb888(rgb, imgSize, imgSize,
                                  tileX0 + 1, tileY0 + 1, tileX0 + halfSize - 2, tileY0 + halfSize - 2,
                                  c.ax, c.ay, rx, ry, pw, ph, c.handle, c.isTubeOrBody);
                break;
            }
        }
    }
}

} // namespace TubeCAD::Workspace::detail
