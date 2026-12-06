// libs/TubeCAD.SheetMetalCore/src/PressBrakeDfmEngine.cpp
// Layer 2 4-Rule Live Press-Brake DFM Engine (Self-Intersection, Min Flange V-Die, Hole/Slot-to-Bend, Relief).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/PressBrakeDfmEngine.h>
#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>
#include "SheetMetalOcctHelpers.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::SheetMetalCore {

namespace {

Vec2 polyCentroid(const Poly2D& poly) {
    if (poly.empty()) return {};
    double sx = 0.0, sy = 0.0;
    for (const Vec2& p : poly) { sx += p.x; sy += p.y; }
    const double inv = 1.0 / static_cast<double>(poly.size());
    return {sx * inv, sy * inv};
}

Vec2 overlapApproxCenter(const Poly2D& a, const Poly2D& b) {
    double ax0 = 1e30, ay0 = 1e30, ax1 = -1e30, ay1 = -1e30;
    double bx0 = 1e30, by0 = 1e30, bx1 = -1e30, by1 = -1e30;
    for (const Vec2& p : a) { ax0 = std::min(ax0, p.x); ax1 = std::max(ax1, p.x); ay0 = std::min(ay0, p.y); ay1 = std::max(ay1, p.y); }
    for (const Vec2& p : b) { bx0 = std::min(bx0, p.x); bx1 = std::max(bx1, p.x); by0 = std::min(by0, p.y); by1 = std::max(by1, p.y); }
    const double ox0 = std::max(ax0, bx0), ox1 = std::min(ax1, bx1);
    const double oy0 = std::max(ay0, by0), oy1 = std::min(ay1, by1);
    if (ox0 <= ox1 && oy0 <= oy1) {
        return {0.5 * (ox0 + ox1), 0.5 * (oy0 + oy1)};
    }
    return polyCentroid(b);
}

// Exact Euclidean distance from point q to oriented bend tangent zone rectangle
// spanning s in [0, L] along (p1 - p0) and t in [-halfStripW, +halfStripW] along normalDir.
double distPointToBendZone(Vec2 q, const FlatBendLine2D& bl) {
    const Vec2 d = detail::vSub(bl.p1, bl.p0);
    const double len = detail::vLen(d);
    if (len <= 1e-6) return detail::vLen(detail::vSub(q, bl.p0));
    const Vec2 u{d.x / len, d.y / len};
    const Vec2 n = detail::vNorm(bl.normalDir);
    const Vec2 rel = detail::vSub(q, bl.p0);
    const double s = detail::vDot(rel, u);
    const double t = detail::vDot(rel, n);
    const double ds = (s < 0.0) ? -s : ((s > len) ? (s - len) : 0.0);
    const double dt = (std::abs(t) > bl.halfStripWidthMm) ? (std::abs(t) - bl.halfStripWidthMm) : 0.0;
    return std::hypot(ds, dt);
}

double distSegToBendZone(Vec2 a, Vec2 b, const FlatBendLine2D& bl) {
    const Vec2 d = detail::vSub(bl.p1, bl.p0);
    const double len = detail::vLen(d);
    if (len <= 1e-6) return std::min(detail::vLen(detail::vSub(a, bl.p0)), detail::vLen(detail::vSub(b, bl.p0)));
    const Vec2 u{d.x / len, d.y / len};
    const Vec2 n = detail::vNorm(bl.normalDir);
    const Vec2 ra = detail::vSub(a, bl.p0);
    const Vec2 rb = detail::vSub(b, bl.p0);
    const double sa = detail::vDot(ra, u), ta = detail::vDot(ra, n);
    const double sb = detail::vDot(rb, u), tb = detail::vDot(rb, n);
    // Exact distance from segment (sa,ta)->(sb,tb) to axis-aligned box [0,len] x [-hw, +hw]
    const double hw = bl.halfStripWidthMm;
    auto boxDist = [&](double s, double t) {
        const double ds = (s < 0.0) ? -s : ((s > len) ? (s - len) : 0.0);
        const double dt = (std::abs(t) > hw) ? (std::abs(t) - hw) : 0.0;
        return std::hypot(ds, dt);
    };
    // Check if segment intersects box via Liang-Barsky slab clipping
    double tMin = 0.0, tMax = 1.0;
    auto clip = [&](double p, double q) -> bool {
        if (std::abs(p) <= 1e-12) return q >= 0.0;
        const double r = q / p;
        if (p < 0.0) { if (r > tMax) return false; if (r > tMin) tMin = r; }
        else { if (r < tMin) return false; if (r < tMax) tMax = r; }
        return true;
    };
    const double ds = sb - sa, dt = tb - ta;
    if (clip(-ds, sa) && clip(ds, len - sa) && clip(-dt, ta + hw) && clip(dt, hw - ta)) {
        return 0.0;
    }
    double best = std::min(boxDist(sa, ta), boxDist(sb, tb));
    // Check closest point on segment to each of the 4 box corners & critical slab crossings
    const Vec2 corners[4] = {{0.0, -hw}, {len, -hw}, {len, hw}, {0.0, hw}};
    const double l2 = ds * ds + dt * dt;
    if (l2 > 1e-12) {
        for (const Vec2& c : corners) {
            const double alpha = std::clamp(((c.x - sa) * ds + (c.y - ta) * dt) / l2, 0.0, 1.0);
            best = std::min(best, boxDist(sa + alpha * ds, ta + alpha * dt));
        }
        const double critS[2] = {0.0, len};
        if (std::abs(ds) > 1e-12) {
            for (double cs : critS) {
                const double alpha = std::clamp((cs - sa) / ds, 0.0, 1.0);
                best = std::min(best, boxDist(sa + alpha * ds, ta + alpha * dt));
            }
        }
        const double critT[2] = {-hw, hw};
        if (std::abs(dt) > 1e-12) {
            for (double ct : critT) {
                const double alpha = std::clamp((ct - ta) / dt, 0.0, 1.0);
                best = std::min(best, boxDist(sa + alpha * ds, ta + alpha * dt));
            }
        }
    }
    return best;
}

double distOpeningToBendZone(const CutOpening2D& op, const FlatBendLine2D& bl) {
    if (op.kind == CutOpeningKind::Circle && op.radiusMm > 1e-4) {
        return std::max(0.0, distPointToBendZone(op.center, bl) - op.radiusMm);
    }
    if (op.contourCW.size() < 3U) {
        return distPointToBendZone(op.center, bl);
    }
    double best = std::numeric_limits<double>::max();
    const size_t n = op.contourCW.size();
    for (size_t i = 0; i < n; ++i) {
        best = std::min(best, distSegToBendZone(op.contourCW[i], op.contourCW[(i + 1U) % n], bl));
    }
    return best;
}

bool isElongatedSlotOpening(const CutOpening2D& op) {
    if (op.kind == CutOpeningKind::Slot) return true;
    if (op.kind == CutOpeningKind::Circle) return false;
    if (op.lengthMm > 0.0 && op.widthMm > 0.0 &&
        std::max(op.lengthMm, op.widthMm) / std::max(0.1, std::min(op.lengthMm, op.widthMm)) >= 1.5) {
        return true;
    }
    return false;
}

} // namespace

PressBrakeDfmReport PressBrakeDfmEngine::analyze(
    const SheetMetalPart& part,
    const FlatPatternProjection2D* precomputedFlat) {
    PressBrakeDfmReport report;
    if (part.flangeTree.empty()) return report;

    FlatPatternProjection2D localFlat;
    const FlatPatternProjection2D* flat = precomputedFlat;
    if (!flat) {
        FlatPatternOptions fOpts;
        fOpts.buildMergedOuterContour = false; // Fast DFM path (< 1 ms): patches + bend lines + openings only!
        fOpts.includeBendNotches = false;
        localFlat = FlatPatternEngine::computeFlatPattern(part, fOpts);
        flat = &localFlat;
    }

    const ShopRuleSpec& rule = part.activeRule;
    const double T = rule.thicknessMm;
    const Geometry::Plane& rootPlane = part.flangeTree[0].localPlane;

    auto pushViolation = [&](PressBrakeDfmViolation v) {
        if (v.severity == DfmSeverity::Error) {
            ++report.errorCount;
            report.hasBlockingError = true;
        } else {
            ++report.warningCount;
        }
        report.allClear = false;
        report.violations.push_back(std::move(v));
    };

    // === RULE 1: Flat Pattern Self-Intersection (ERR_FLAT_SELF_INTERSECTION > 0.01 mm^2) ===
    const auto& patches = flat->flangePatches;
    for (size_t i = 0; i < patches.size(); ++i) {
        for (size_t j = i + 1U; j < patches.size(); ++j) {
            const auto& pA = patches[i];
            const auto& pB = patches[j];
            if (pA.polygonCCW.size() < 3U || pB.polygonCCW.size() < 3U) continue;
            Vec2 loc2D{};
            const double area = detail::convexOrGeneralPolyIntersectArea2D(pA.polygonCCW, pB.polygonCCW, &loc2D);
            if (area > kSelfIntersectionAreaThresholdMm2) {
                if (std::abs(loc2D.x) < 1e-9 && std::abs(loc2D.y) < 1e-9) {
                    loc2D = overlapApproxCenter(pA.polygonCCW, pB.polygonCCW);
                }
                PressBrakeDfmViolation v;
                v.severity = DfmSeverity::Error;
                v.code = QStringLiteral("ERR_FLAT_SELF_INTERSECTION");
                v.flangeId = pB.flangeId;
                v.bendId = pB.parentBendId;
                v.actualValueMm = area;
                v.requiredValueMm = kSelfIntersectionAreaThresholdMm2;
                v.locationFlat2D = loc2D;
                v.location3D = rootPlane.toWorld3D(loc2D.x, loc2D.y);
                v.message = QStringLiteral("Flat pattern self-intersection between Flange %1 and Flange %2 (overlap = %3 mm^2 > 0.01 mm^2).")
                    .arg(pA.flangeId).arg(pB.flangeId).arg(area, 0, 'f', 2);
                v.suggestion = QStringLiteral("Shorten overlapping flange length, increase corner miter gap, or add relief cut.");
                pushViolation(std::move(v));
            }
        }
    }

    // === RULE 2: Min Flange Length vs Press-Brake V-Die (WARN_MIN_FLANGE_VDIE < max(4T+R, 0.7*V)) ===
    for (size_t i = 0; i < part.flangeTree.size(); ++i) {
        const FlangeFaceNode& fn = part.flangeTree[i];
        if (fn.isHemReturn || fn.isRolledArcOnly) continue;
        const BendNode* bend = nullptr;
        if (i == 0U) {
            if (fn.ovsFlangeLengthMm <= 1e-4) continue; // Closed base plate (not an open-contour leg)
            for (const auto& b : part.bendTree) {
                if (b.parentFlangeId == fn.id && b.edgeState != BendEdgeState::Rip && !b.isHem) {
                    bend = &b;
                    break;
                }
            }
        } else {
            bend = part.findBendById(fn.parentBendId);
        }
        if (!bend || bend->edgeState == BendEdgeState::Rip || bend->isHem) continue;

        const double rEff = bend->effectiveRadiusMm(rule);
        const double lMin = std::max(4.0 * T + rEff, 0.7 * rule.vDieWidthMm);
        double actualLen = fn.ovsFlangeLengthMm;
        if (actualLen <= 1e-4) {
            double maxX = 0.0;
            for (const Vec2& p : fn.outerPolygon2D) maxX = std::max(maxX, p.x);
            actualLen = maxX + bend->computedOssbMm;
        }
        if (actualLen < lMin - 1e-4) {
            const Vec2 cLocal = polyCentroid(fn.outerPolygon2D);
            PressBrakeDfmViolation v;
            v.severity = DfmSeverity::Warning;
            v.code = QStringLiteral("WARN_MIN_FLANGE_VDIE");
            v.flangeId = fn.id;
            v.bendId = bend->id;
            v.actualValueMm = actualLen;
            v.requiredValueMm = lMin;
            v.location3D = fn.localPlane.toWorld3D(cLocal.x, cLocal.y);
            for (const auto& fp : patches) {
                if (fp.flangeId == fn.id) { v.locationFlat2D = polyCentroid(fp.polygonCCW); break; }
            }
            v.message = QStringLiteral("Flange %1 length %2 mm is shorter than V-Die minimum %3 mm (max(4T+R, 0.7*V%4)).")
                .arg(fn.id).arg(actualLen, 0, 'f', 2).arg(lMin, 0, 'f', 2).arg(rule.vDieWidthMm, 0, 'f', 0);
            v.suggestion = QStringLiteral("Increase flange length to >= %1 mm or switch to a narrower V-Die.")
                .arg(lMin, 0, 'f', 2);
            pushViolation(std::move(v));
        }
    }

    // === RULE 3: Hole-to-Bend (2.5T + R) & Slot-to-Bend (4.0T + R) ===
    for (const auto& op : flat->flatOpenings) {
        if (op.spansBend) continue; // Intentional Normal Cut across bend zone
        const bool isSlot = isElongatedSlotOpening(op);

        double worstDelta = 0.0;
        bool violated = false;
        double worstDist = 0.0;
        double worstReq = 0.0;
        int worstBendId = -1;

        for (const auto& bl : flat->bendLines) {
            if (bl.isRip) continue;
            const double req = isSlot ? (4.0 * T + bl.insideRadiusMm) : (2.5 * T + bl.insideRadiusMm);
            const double dist = distOpeningToBendZone(op, bl);
            if (dist < req - 1e-4 && (req - dist) > worstDelta) {
                violated = true;
                worstDelta = req - dist;
                worstDist = dist;
                worstReq = req;
                worstBendId = bl.bendId;
            }
        }
        if (violated) {
            PressBrakeDfmViolation v;
            v.severity = DfmSeverity::Warning;
            v.code = isSlot ? QStringLiteral("WARN_SLOT_TO_BEND") : QStringLiteral("WARN_HOLE_TO_BEND");
            v.bendId = worstBendId;
            v.openingId = op.id;
            v.actualValueMm = worstDist;
            v.requiredValueMm = worstReq;
            v.locationFlat2D = op.center;
            v.location3D = rootPlane.toWorld3D(op.center.x, op.center.y);
            if (const FlangeFaceNode* host = part.findFlangeById(op.hostFlangeId)) {
                for (const auto& lo : host->openings2D) {
                    if (lo.id == op.id) {
                        v.location3D = host->localPlane.toWorld3D(lo.center.x, lo.center.y);
                        break;
                    }
                }
            }
            v.message = QStringLiteral("%1 #%2 is %3 mm from Bend #%4 tangent (< minimum %5 mm; deformation risk).")
                .arg(isSlot ? QStringLiteral("Slot") : QStringLiteral("Hole"))
                .arg(op.id).arg(worstDist, 0, 'f', 2).arg(worstBendId).arg(worstReq, 0, 'f', 2);
            v.suggestion = QStringLiteral("Move opening +%1 mm further from bend tangent line.")
                .arg(worstReq - worstDist, 0, 'f', 2);
            pushViolation(std::move(v));
        }
    }

    // === RULE 4: Missing or Shallow Bend Relief (WARN_MISSING_RELIEF < T + R) ===
    for (size_t i = 1; i < part.flangeTree.size(); ++i) {
        const FlangeFaceNode& fn = part.flangeTree[i];
        if (!fn.requiresRelief) continue;
        const BendNode* bend = part.findBendById(fn.parentBendId);
        if (!bend || bend->edgeState == BendEdgeState::Rip) continue;

        const double rEff = bend->effectiveRadiusMm(rule);
        const double reqDepth = T + rEff;
        double effectiveDepth = fn.hasReliefCut ? fn.reliefDepthMm : 0.0;
        for (const auto& cr : part.cornerReliefs) {
            if (cr.flangeId == fn.id || cr.bendId == bend->id) {
                effectiveDepth = std::max(effectiveDepth, cr.depthMm);
            }
        }
        if (effectiveDepth < reqDepth - 1e-4) {
            PressBrakeDfmViolation v;
            v.severity = DfmSeverity::Warning;
            v.code = QStringLiteral("WARN_MISSING_RELIEF");
            v.flangeId = fn.id;
            v.bendId = bend->id;
            v.actualValueMm = effectiveDepth;
            v.requiredValueMm = reqDepth;
            v.locationFlat2D = fn.attachStartParent2D;
            v.location3D = bend->bendAxisOrigin;
            v.message = QStringLiteral("Flange %1 bend relief depth %2 mm is below required T+R = %3 mm (tearing risk).")
                .arg(fn.id).arg(effectiveDepth, 0, 'f', 2).arg(reqDepth, 0, 'f', 2);
            v.suggestion = QStringLiteral("Apply Obround/Circular Relief with depth >= %1 mm.").arg(reqDepth, 0, 'f', 2);
            pushViolation(std::move(v));
        }
    }

    return report;
}

} // namespace TubeCAD::SheetMetalCore
