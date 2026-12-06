// libs/TubeCAD.Viewer/src/Selection/BoxSelectionMath.cpp
// Pure Liang-Barsky & screen-space containment/intersection math for 2D/3D Box Selection.
#include <TubeCAD/Viewer/Selection/BoxSelectionMath.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Viewer {

ScreenRect ScreenRect::fromCorners(const ScreenPt& a, const ScreenPt& b)
{
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y)};
}

BoxSelectMode BoxSelectionMath::classifyDirection(double startX, double endX) noexcept
{
    return (endX >= startX) ? BoxSelectMode::WindowContained : BoxSelectMode::CrossingIntersect;
}

bool BoxSelectionMath::exceedsDragThreshold(const ScreenPt& start, const ScreenPt& current, double thresholdPx) noexcept
{
    const double dx = current.x - start.x;
    const double dy = current.y - start.y;
    return (dx * dx + dy * dy) >= (thresholdPx * thresholdPx);
}

bool BoxSelectionMath::pointInRect(const ScreenPt& pt, const ScreenRect& rect) noexcept
{
    if (!rect.isValid()) return false;
    return pt.x >= rect.minX && pt.x <= rect.maxX && pt.y >= rect.minY && pt.y <= rect.maxY;
}

bool BoxSelectionMath::segmentIntersectsRect(const ScreenPt& a, const ScreenPt& b, const ScreenRect& rect) noexcept
{
    if (!rect.isValid()) return false;
    if (pointInRect(a, rect) || pointInRect(b, rect)) return true;

    // Liang-Barsky parametric clipping on [0, 1]
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    double t0 = 0.0;
    double t1 = 1.0;

    auto clip = [&](double p, double q) -> bool {
        if (std::abs(p) <= 1e-12) return q >= 0.0;
        const double r = q / p;
        if (p < 0.0) {
            if (r > t1) return false;
            if (r > t0) t0 = r;
        } else {
            if (r < t0) return false;
            if (r < t1) t1 = r;
        }
        return true;
    };

    return clip(-dx, a.x - rect.minX) &&
           clip(dx, rect.maxX - a.x) &&
           clip(-dy, a.y - rect.minY) &&
           clip(dy, rect.maxY - a.y) &&
           (t0 <= t1);
}

bool BoxSelectionMath::segmentMatchesBox(const ScreenPt& a, const ScreenPt& b,
                                         const ScreenRect& rect, BoxSelectMode mode) noexcept
{
    if (!rect.isValid()) return false;
    if (mode == BoxSelectMode::WindowContained) {
        return pointInRect(a, rect) && pointInRect(b, rect);
    }
    return segmentIntersectsRect(a, b, rect);
}

bool BoxSelectionMath::polylineMatchesBox(const std::vector<ScreenPt>& pts, bool closed,
                                          const ScreenRect& rect, BoxSelectMode mode) noexcept
{
    if (pts.empty() || !rect.isValid()) return false;
    if (pts.size() == 1) return pointInRect(pts[0], rect);

    if (mode == BoxSelectMode::WindowContained) {
        for (const auto& pt : pts) {
            if (!pointInRect(pt, rect)) return false;
        }
        return true;
    }

    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        if (segmentIntersectsRect(pts[i], pts[i + 1], rect)) return true;
    }
    if (closed && pts.size() >= 3) {
        if (segmentIntersectsRect(pts.back(), pts.front(), rect)) return true;
    }
    return false;
}

bool BoxSelectionMath::projectedAabbMatchesBox(const std::vector<ScreenPt>& projectedCorners,
                                               const ScreenRect& rect, BoxSelectMode mode) noexcept
{
    if (projectedCorners.empty() || !rect.isValid()) return false;

    if (mode == BoxSelectMode::WindowContained) {
        for (const auto& pt : projectedCorners) {
            if (!pointInRect(pt, rect)) return false;
        }
        return true;
    }

    // Crossing: screen-space bounding hull of the projected 3D body overlaps selection rect
    double bMinX = projectedCorners[0].x, bMaxX = projectedCorners[0].x;
    double bMinY = projectedCorners[0].y, bMaxY = projectedCorners[0].y;
    for (const auto& pt : projectedCorners) {
        bMinX = std::min(bMinX, pt.x);
        bMaxX = std::max(bMaxX, pt.x);
        bMinY = std::min(bMinY, pt.y);
        bMaxY = std::max(bMaxY, pt.y);
    }
    return !(bMaxX < rect.minX || bMinX > rect.maxX || bMaxY < rect.minY || bMinY > rect.maxY);
}

std::set<int> BoxSelectionMath::applySelectionModifier(const std::set<int>& existing,
                                                       const std::set<int>& hits,
                                                       BoxModifierMode mode)
{
    if (mode == BoxModifierMode::Replace) return hits;
    std::set<int> out = existing;
    if (mode == BoxModifierMode::UnionShift) {
        out.insert(hits.begin(), hits.end());
        return out;
    }
    for (int id : hits) {
        if (auto it = out.find(id); it != out.end()) out.erase(it);
        else out.insert(id);
    }
    return out;
}

} // namespace TubeCAD::Viewer
