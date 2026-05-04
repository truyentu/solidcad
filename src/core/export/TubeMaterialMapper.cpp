#include "TubeMaterialMapper.h"

#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::Export {

TubeMaterialMapper::TubeMaterialMapper(const DevelopedCenterline& c)
    : m_centerline(c) {
}

std::optional<MaterialPoint> TubeMaterialMapper::bentPointToMaterial(const gp_Pnt& p) const {
    auto s = m_centerline.projectPointToS(p);
    if (!s) {
        return std::nullopt;
    }

    auto f = m_centerline.frameAt(*s);
    if (!f) {
        return std::nullopt;
    }

    const gp_Vec v(f->origin, p);
    const double n = v.Dot(gp_Vec(f->normal));
    const double b = v.Dot(gp_Vec(f->binormal));
    const double r = std::sqrt(n * n + b * b);
    if (r <= kDistanceToleranceMm) {
        return std::nullopt;
    }

    const double tangentResidual = std::abs(v.Dot(gp_Vec(f->tangent)));
    const double tangentTolerance = std::max(1.0e-4, 1.0e-6 * r);
    if (tangentResidual > tangentTolerance) {
        return std::nullopt;
    }

    return MaterialPoint{*s, std::atan2(b, n), r};
}

gp_Pnt TubeMaterialMapper::materialToStraightPoint(const MaterialPoint& mp) const {
    return gp_Pnt(
        mp.sMm,
        mp.radiusMm * std::cos(mp.thetaRad),
        mp.radiusMm * std::sin(mp.thetaRad));
}

void TubeMaterialMapper::annotateBendOverlap(MappedNotchLoop& loop) const {
    loop.sMinMm = 0;
    loop.sMaxMm = 0;
    loop.overlapsBend = false;
    loop.overlapBendIds.clear();
    loop.warnings.clear();

    if (loop.materialPoints.empty()) {
        return;
    }

    loop.sMinMm = std::numeric_limits<double>::max();
    loop.sMaxMm = -std::numeric_limits<double>::max();
    for (const auto& p : loop.materialPoints) {
        loop.sMinMm = std::min(loop.sMinMm, p.sMm);
        loop.sMaxMm = std::max(loop.sMaxMm, p.sMm);
    }

    for (const auto& z : m_centerline.bendZones()) {
        if (loop.sMaxMm >= z.sStartMm - kDistanceToleranceMm
            && loop.sMinMm <= z.sEndMm + kDistanceToleranceMm) {
            loop.overlapsBend = true;
            loop.overlapBendIds.push_back(z.id);
            loop.warnings.push_back(
                QStringLiteral("Notch ") + loop.id +
                QStringLiteral(" overlaps bend zone ") + z.id +
                QStringLiteral(" with geometric-only compensation."));
        }
    }
}

} // namespace TubeCAD::Export
