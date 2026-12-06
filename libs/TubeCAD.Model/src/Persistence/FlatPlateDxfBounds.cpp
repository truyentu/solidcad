// libs/TubeCAD.Model/src/Persistence/FlatPlateDxfBounds.cpp
#include "FlatPlateDxfBounds.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::Model::Detail {

namespace {

using Pt2 = std::pair<double, double>;

double dist2(const Pt2& a, const Pt2& b)
{
    return std::hypot(a.first - b.first, a.second - b.second);
}

double cross2(const Pt2& o, const Pt2& a, const Pt2& b)
{
    return (a.first - o.first) * (b.second - o.second) -
           (a.second - o.second) * (b.first - o.first);
}

} // namespace

void computeMinAreaBlankRect2D(
    const std::vector<Pt2>& outerPoints,
    double& outWidthMm,
    double& outLengthMm)
{
    outWidthMm = 0.0;
    outLengthMm = 0.0;
    if (outerPoints.size() < 2) return;

    std::vector<Pt2> sorted = outerPoints;
    std::sort(sorted.begin(), sorted.end(), [](const Pt2& a, const Pt2& b) {
        return (std::abs(a.first - b.first) > 1e-7) ? (a.first < b.first) : (a.second < b.second);
    });

    std::vector<Pt2> uniq;
    uniq.reserve(sorted.size());
    for (const auto& p : sorted) {
        if (uniq.empty() || dist2(uniq.back(), p) > 1e-6) {
            uniq.push_back(p);
        }
    }
    if (uniq.size() < 2) return;

    // Andrew's Monotone Chain 2D Convex Hull
    std::vector<Pt2> hull;
    hull.reserve(uniq.size() * 2);
    for (const auto& p : uniq) {
        while (hull.size() >= 2 && cross2(hull[hull.size() - 2], hull.back(), p) <= 1e-9) {
            hull.pop_back();
        }
        hull.push_back(p);
    }
    const std::size_t lowerSz = hull.size();
    for (int i = static_cast<int>(uniq.size()) - 2; i >= 0; --i) {
        const auto& p = uniq[static_cast<std::size_t>(i)];
        while (hull.size() > lowerSz && cross2(hull[hull.size() - 2], hull.back(), p) <= 1e-9) {
            hull.pop_back();
        }
        hull.push_back(p);
    }
    if (hull.size() > 1) hull.pop_back();
    if (hull.size() < 2) return;

    // Minimum-area enclosing rectangle over all convex hull edge orientations (Rotating Calipers)
    double bestArea = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < hull.size(); ++i) {
        const Pt2& a = hull[i];
        const Pt2& b = hull[(i + 1) % hull.size()];
        const double len = dist2(a, b);
        if (len <= 1e-9) continue;
        const double ux = (b.first - a.first) / len;
        const double uy = (b.second - a.second) / len;
        const double vx = -uy;
        const double vy = ux;
        double minU = std::numeric_limits<double>::infinity(), maxU = -minU;
        double minV = minU, maxV = -minU;
        for (const auto& p : hull) {
            const double pu = p.first * ux + p.second * uy;
            const double pv = p.first * vx + p.second * vy;
            minU = std::min(minU, pu);
            maxU = std::max(maxU, pu);
            minV = std::min(minV, pv);
            maxV = std::max(maxV, pv);
        }
        const double w = maxU - minU;
        const double h = maxV - minV;
        const double area = w * h;
        if (area < bestArea) {
            bestArea = area;
            outWidthMm = std::min(w, h);
            outLengthMm = std::max(w, h);
        }
    }
}

} // namespace TubeCAD::Model::Detail
