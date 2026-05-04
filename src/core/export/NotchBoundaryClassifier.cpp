#include "NotchBoundaryClassifier.h"

#include "DevelopedCenterline.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

namespace TubeCAD::Export {
namespace {

constexpr double kDuplicatePointToleranceMm = 1.0e-5;
constexpr double kWallLoopRadiusToleranceMm = 0.75;

std::vector<gp_Pnt> sanitize(const std::vector<gp_Pnt>& points) {
    std::vector<gp_Pnt> out;
    out.reserve(points.size());
    for (const gp_Pnt& point : points) {
        if (!out.empty() && out.back().Distance(point) <= kDuplicatePointToleranceMm) {
            continue;
        }
        out.push_back(point);
    }

    if (out.size() >= 2 && out.front().Distance(out.back()) <= kDuplicatePointToleranceMm) {
        out.pop_back();
    }
    return out;
}

double averageRadius(const DevelopedCenterline& centerline, const std::vector<gp_Pnt>& points) {
    double sum = 0.0;
    int count = 0;
    for (const gp_Pnt& point : points) {
        auto s = centerline.projectPointToS(point);
        if (!s) {
            continue;
        }

        auto frame = centerline.frameAt(*s);
        if (!frame) {
            continue;
        }

        sum += frame->origin.Distance(point);
        ++count;
    }

    return count > 0 ? sum / static_cast<double>(count) : std::numeric_limits<double>::quiet_NaN();
}

} // namespace

std::vector<ClassifiedNotchFeature> NotchBoundaryClassifier::classify(const TubeMember& tube) const {
    DevelopedCenterline centerline;
    if (!centerline.buildFromTube(tube)) {
        return {};
    }

    std::map<QString, std::vector<const TubeNotchBoundaryLoop*>> byFeature;
    for (const TubeNotchBoundaryLoop& loop : tube.explicitNotchLoops) {
        const QString key = loop.sourceFeature.isEmpty() ? loop.id : loop.sourceFeature;
        byFeature[key].push_back(&loop);
    }

    const double outerRadius = tube.outerDiameter * 0.5;
    const double innerRadius = outerRadius - tube.wallThickness;
    std::vector<ClassifiedNotchFeature> features;
    features.reserve(byFeature.size());

    for (const auto& entry : byFeature) {
        ClassifiedNotchFeature feature;
        feature.sourceFeature = entry.first;
        const bool singleLoopFeature = entry.second.size() == 1;
        double bestOuterError = std::numeric_limits<double>::max();
        double bestInnerError = std::numeric_limits<double>::max();

        for (const TubeNotchBoundaryLoop* source : entry.second) {
            ClassifiedNotchLoop loop;
            loop.id = source->id;
            loop.sourceFeature = source->sourceFeature;
            loop.bentPoints = sanitize(source->points);
            if (loop.bentPoints.size() < 3) {
                feature.warnings << QStringLiteral("Skipping loop %1: fewer than three points.").arg(source->id);
                continue;
            }

            loop.averageRadiusMm = averageRadius(centerline, loop.bentPoints);
            const double outerError = std::abs(loop.averageRadiusMm - outerRadius);
            const double innerError = std::abs(loop.averageRadiusMm - innerRadius);
            loop.role = outerError <= innerError ? NotchLoopRole::Outer : NotchLoopRole::Inner;
            loop.targetRadiusMm = loop.role == NotchLoopRole::Outer ? outerRadius : innerRadius;
            loop.radiusErrorMm = std::min(outerError, innerError);
            if (singleLoopFeature && loop.radiusErrorMm > kWallLoopRadiusToleranceMm) {
                loop.role = NotchLoopRole::Unknown;
                loop.targetRadiusMm = 0.0;
                feature.warnings << QStringLiteral("Loop %1 is mixed-radius; OD-only topology will classify it.").arg(source->id);
                feature.loops.push_back(loop);
                continue;
            }
            feature.loops.push_back(loop);

            if (loop.role == NotchLoopRole::Outer && outerError < bestOuterError) {
                bestOuterError = outerError;
                feature.outerLoop = loop;
            }
            if (loop.role == NotchLoopRole::Inner && innerError < bestInnerError) {
                bestInnerError = innerError;
                feature.innerLoop = loop;
            }
        }

        features.push_back(std::move(feature));
    }

    return features;
}

} // namespace TubeCAD::Export
