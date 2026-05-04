#include "NotchLoopExtractor.h"

#include "DevelopedCenterline.h"

#include <BRep_Tool.hxx>
#include <Geom_Curve.hxx>
#include <gp_Trsf.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <utility>

namespace TubeCAD::Export {

namespace {

constexpr double kDuplicatePointToleranceMm = 1.0e-5;
constexpr double kImportedOdLoopMaxSegmentMm = 25.0;

std::vector<gp_Pnt> sanitizedLoopPoints(const std::vector<gp_Pnt>& points) {
    std::vector<gp_Pnt> sanitized;
    sanitized.reserve(points.size());

    for (const gp_Pnt& point : points) {
        if (!sanitized.empty() && sanitized.back().Distance(point) <= kDuplicatePointToleranceMm) {
            continue;
        }
        sanitized.push_back(point);
    }

    if (sanitized.size() >= 2 && sanitized.front().Distance(sanitized.back()) <= kDuplicatePointToleranceMm) {
        sanitized.pop_back();
    }

    return sanitized;
}

double averageRadiusFromCenterline(const TubeMember& tube,
                                   const DevelopedCenterline& centerline,
                                   const std::vector<gp_Pnt>& points) {
    double sumRadius = 0.0;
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

        sumRadius += frame->origin.Distance(point);
        ++count;
    }

    if (count == 0) {
        return -std::numeric_limits<double>::max();
    }

    return sumRadius / static_cast<double>(count);
}

struct LoopMaterialBounds {
    bool valid = false;
    double sMinMm = std::numeric_limits<double>::max();
    double sMaxMm = -std::numeric_limits<double>::max();
};

LoopMaterialBounds materialBoundsFromCenterline(const DevelopedCenterline& centerline,
                                                const std::vector<gp_Pnt>& points) {
    LoopMaterialBounds bounds;
    for (const gp_Pnt& point : points) {
        auto s = centerline.projectPointToS(point);
        if (!s) {
            continue;
        }
        bounds.valid = true;
        bounds.sMinMm = std::min(bounds.sMinMm, *s);
        bounds.sMaxMm = std::max(bounds.sMaxMm, *s);
    }
    return bounds;
}

bool touchesTubeEnd(const LoopMaterialBounds& bounds,
                    double developedLengthMm,
                    double endToleranceMm = 2.0) {
    return bounds.valid &&
        (bounds.sMinMm <= endToleranceMm ||
         developedLengthMm - bounds.sMaxMm <= endToleranceMm);
}

bool isBodyOdFallbackLoop(const TubeNotchBoundaryLoop& loop) {
    return loop.extraction.contains(QStringLiteral("bodyOdFaceInnerLoop"), Qt::CaseInsensitive) ||
           loop.id.contains(QStringLiteral("_body_od_loop"), Qt::CaseInsensitive);
}

double maxPointSegmentLengthMm(const std::vector<gp_Pnt>& points) {
    double maxSegment = 0.0;
    for (size_t i = 1; i < points.size(); ++i) {
        maxSegment = std::max(maxSegment, points[i - 1].Distance(points[i]));
    }
    return maxSegment;
}

} // namespace

std::vector<NotchLoop> NotchLoopExtractor::extract(
    const RollCageProject& project,
    const TubeMember& tube,
    double sampleToleranceMm) const {
    (void)project;
    return extractFromTube(tube, sampleToleranceMm);
}

std::vector<NotchLoop> NotchLoopExtractor::extractFromTube(
    const TubeMember& tube,
    double sampleToleranceMm) const {
    if (!tube.explicitNotchLoops.empty()) {
        return extractExplicitBoundaryLoops(tube);
    }

    if (!tube.isBuilt || !tube.isTrimmed || tube.trimmedShape.IsNull()) {
        return {};
    }

    return extractFallbackBoundaryLoops(tube, sampleToleranceMm);
}

std::vector<NotchLoop> NotchLoopExtractor::extractExplicitBoundaryLoops(const TubeMember& tube) const {
    DevelopedCenterline centerline;
    const bool hasCenterline = centerline.buildFromTube(tube);

    std::map<QString, std::vector<const TubeNotchBoundaryLoop*>> loopsByFeature;
    for (const TubeNotchBoundaryLoop& explicitLoop : tube.explicitNotchLoops) {
        const QString featureKey = explicitLoop.sourceFeature.isEmpty()
            ? explicitLoop.id
            : explicitLoop.sourceFeature;
        loopsByFeature[featureKey].push_back(&explicitLoop);
    }

    std::vector<NotchLoop> loops;
    loops.reserve(loopsByFeature.size());

    for (const auto& entry : loopsByFeature) {
        const TubeNotchBoundaryLoop* selectedPrimaryLoop = nullptr;
        std::vector<gp_Pnt> selectedPrimaryPoints;
        double bestPrimaryScore = std::numeric_limits<double>::max();
        bool bestPrimaryTouchesEnd = false;
        const TubeNotchBoundaryLoop* selectedLegacyLoop = nullptr;
        std::vector<gp_Pnt> selectedLegacyPoints;
        double bestLegacyScore = std::numeric_limits<double>::max();
        bool bestLegacyTouchesEnd = false;

        for (const TubeNotchBoundaryLoop* explicitLoop : entry.second) {
            const bool isLegacyFallback = explicitLoop->extraction.startsWith(QStringLiteral("legacyFallback:"));
            std::vector<gp_Pnt> points = sanitizedLoopPoints(explicitLoop->points);
            if (points.size() < 3) {
                continue;
            }
            if (!isLegacyFallback && isBodyOdFallbackLoop(*explicitLoop) &&
                maxPointSegmentLengthMm(points) > kImportedOdLoopMaxSegmentMm) {
                continue;
            }

            double score = 0.0;
            bool loopTouchesEnd = false;
            if (hasCenterline) {
                const double averageRadius = averageRadiusFromCenterline(tube, centerline, points);
                score = std::abs(averageRadius - tube.outerDiameter * 0.5);
                loopTouchesEnd = touchesTubeEnd(
                    materialBoundsFromCenterline(centerline, points),
                    centerline.totalLengthMm());
            }

            if (isLegacyFallback) {
                if (!selectedLegacyLoop ||
                    (loopTouchesEnd && !bestLegacyTouchesEnd) ||
                    (loopTouchesEnd == bestLegacyTouchesEnd && score < bestLegacyScore)) {
                    selectedLegacyLoop = explicitLoop;
                    selectedLegacyPoints = std::move(points);
                    bestLegacyScore = score;
                    bestLegacyTouchesEnd = loopTouchesEnd;
                }
                continue;
            }

            if (!selectedPrimaryLoop ||
                (loopTouchesEnd && !bestPrimaryTouchesEnd) ||
                (loopTouchesEnd == bestPrimaryTouchesEnd && score < bestPrimaryScore)) {
                selectedPrimaryLoop = explicitLoop;
                selectedPrimaryPoints = std::move(points);
                bestPrimaryScore = score;
                bestPrimaryTouchesEnd = loopTouchesEnd;
            }
        }

        if (selectedPrimaryLoop && selectedLegacyLoop &&
            isBodyOdFallbackLoop(*selectedPrimaryLoop) &&
            bestLegacyTouchesEnd && !bestPrimaryTouchesEnd) {
            selectedPrimaryLoop = nullptr;
            selectedPrimaryPoints.clear();
        }

        auto appendSelected = [&](const TubeNotchBoundaryLoop* selectedLoop, std::vector<gp_Pnt>& selectedPoints) {
            if (!selectedLoop || selectedPoints.size() < 3) {
                return;
            }
            NotchLoop loop;
            loop.id = selectedLoop->id.isEmpty()
                ? QStringLiteral("explicit_notch_%1").arg(loops.size() + 1)
                : selectedLoop->id;
            loop.tubeId = tube.id;
            loop.relatedTubeId = -1;
            loop.bentPoints = std::move(selectedPoints);
            loops.push_back(std::move(loop));
        };

        appendSelected(selectedPrimaryLoop, selectedPrimaryPoints);
        appendSelected(selectedLegacyLoop, selectedLegacyPoints);
    }

    return loops;
}

std::vector<NotchLoop> NotchLoopExtractor::extractFallbackBoundaryLoops(
    const TubeMember& tube,
    double sampleToleranceMm) const {
    const double safeTolerance =
        (std::isfinite(sampleToleranceMm) && sampleToleranceMm > 0.0)
            ? sampleToleranceMm
            : 0.25;
    const int sampleCount = std::max(8, static_cast<int>(10.0 / std::max(0.05, safeTolerance)));

    std::vector<NotchLoop> loops;
    int loopIndex = 1;

    for (TopExp_Explorer ex(tube.trimmedShape, TopAbs_EDGE); ex.More(); ex.Next()) {
        const TopoDS_Edge edge = TopoDS::Edge(ex.Current());

        TopLoc_Location location;
        Standard_Real first = 0.0;
        Standard_Real last = 0.0;
        Handle(Geom_Curve) curve = BRep_Tool::Curve(edge, location, first, last);
        if (curve.IsNull() || !std::isfinite(first) || !std::isfinite(last)) {
            continue;
        }

        NotchLoop loop;
        loop.id = QStringLiteral("N%1").arg(loopIndex++);
        loop.tubeId = tube.id;
        loop.bentPoints.reserve(static_cast<size_t>(sampleCount + 1));

        const gp_Trsf transform = location.Transformation();
        for (int i = 0; i <= sampleCount; ++i) {
            const double u = static_cast<double>(i) / static_cast<double>(sampleCount);
            const Standard_Real parameter = first + (last - first) * u;
            gp_Pnt point = curve->Value(parameter);
            point.Transform(transform);
            loop.bentPoints.push_back(point);
        }

        if (loop.bentPoints.size() >= 3) {
            loops.push_back(std::move(loop));
        }
    }

    return loops;
}

} // namespace TubeCAD::Export
