#include "OdFootprintCandidateResolver.h"

#include "TubeMaterialMapper.h"

#include <algorithm>
#include <limits>

namespace TubeCAD::Export {

namespace {

constexpr int kSparseSketchFallbackPointLimit = 8;
constexpr int kDenseGeometryLoopPointThreshold = 64;

void updateMaterialLoopBounds(MaterialNotchLoop& loop) {
    if (loop.materialPoints.empty()) {
        return;
    }

    loop.sMinMm = std::numeric_limits<double>::max();
    loop.sMaxMm = -std::numeric_limits<double>::max();
    loop.thetaMinRad = std::numeric_limits<double>::max();
    loop.thetaMaxRad = -std::numeric_limits<double>::max();
    double radiusSum = 0.0;
    for (const MaterialPoint& point : loop.materialPoints) {
        loop.sMinMm = std::min(loop.sMinMm, point.sMm);
        loop.sMaxMm = std::max(loop.sMaxMm, point.sMm);
        loop.thetaMinRad = std::min(loop.thetaMinRad, point.thetaRad);
        loop.thetaMaxRad = std::max(loop.thetaMaxRad, point.thetaRad);
        radiusSum += point.radiusMm;
    }
    loop.thetaSpanRad = loop.thetaMaxRad - loop.thetaMinRad;
    loop.radiusAverageMm = radiusSum / static_cast<double>(loop.materialPoints.size());
}

double maxMaterialSegmentLength(const MaterialNotchLoop& loop) {
    double maxLength = 0.0;
    for (size_t i = 1; i < loop.straightPreviewPoints.size(); ++i) {
        maxLength = std::max(maxLength, loop.straightPreviewPoints[i - 1].Distance(loop.straightPreviewPoints[i]));
    }
    if (loop.straightPreviewPoints.size() > 2) {
        maxLength = std::max(maxLength, loop.straightPreviewPoints.back().Distance(loop.straightPreviewPoints.front()));
    }
    return maxLength;
}

int countIntentSegments(const TubeCutExtrudeIntent& intent) {
    int count = 0;
    for (const TubeCutterContour& contour : intent.contours) {
        count += static_cast<int>(contour.segments.size());
    }
    return count;
}

bool loopMatchesFeature(const NotchLoop& loop, const QString& featureKey) {
    return !featureKey.isEmpty() &&
        (loop.id.compare(featureKey, Qt::CaseInsensitive) == 0 ||
         loop.id.startsWith(featureKey + QStringLiteral("_"), Qt::CaseInsensitive));
}

bool isSketchFallbackIntent(const TubeCutExtrudeIntent& intent) {
    return intent.warning.contains(QStringLiteral("sketch fallback"), Qt::CaseInsensitive);
}

bool isOdLoopId(const QString& id) {
    return id.contains(QStringLiteral("_od_loop"), Qt::CaseInsensitive) ||
           id.contains(QStringLiteral("_body_od_loop"), Qt::CaseInsensitive);
}

bool isLegacyLoopId(const QString& id) {
    return id.endsWith(QStringLiteral("__legacy"), Qt::CaseInsensitive) ||
           id.contains(QStringLiteral("legacy"), Qt::CaseInsensitive);
}

int scoreCandidate(const OdFootprintCandidate& candidate) {
    int score = 0;
    if (candidate.valid && candidate.mappedPointCount >= 32) {
        score += 100;
    }
    if (candidate.source == OdFootprintCandidateSource::CutExtrudeOdSection && candidate.mappingFailureCount == 0) {
        score += 35;
    }
    if (candidate.source == OdFootprintCandidateSource::OdBoundaryLoop && candidate.mappingFailureCount == 0) {
        score += 30;
    }
    if (candidate.source == OdFootprintCandidateSource::BoundaryLoop && candidate.mappingFailureCount == 0) {
        score += 20;
    }
    if (candidate.cutTopology.stats.kind != OuterSurfaceCutKind::Unknown) {
        score += 20;
    }
    if (candidate.mappedPointCount >= 64) {
        score += 15;
    }
    if (candidate.mappingFailureCount > 0) {
        score -= 120;
    }
    if (candidate.fromSketchFallback && candidate.sourcePointCount <= kSparseSketchFallbackPointLimit) {
        score -= 80;
    }
    if (candidate.maxSegmentLengthMm > 8.0) {
        score -= 60;
    }
    if (candidate.cutTopology.stats.kind == OuterSurfaceCutKind::Unknown) {
        score -= 50;
    }
    if (candidate.mappedPointCount < 16) {
        score -= 40;
    }
    if (candidate.denseGeometryLoopAvailable && candidate.fromSketchFallback && candidate.mappingFailureCount > 0) {
        score -= 80;
    }
    return score;
}

std::optional<OdFootprintCandidate> buildCutExtrudeCandidate(
    const OdFootprintResolverInput& input,
    bool denseGeometryLoopAvailable) {
    if (!input.cutExtrude) {
        return std::nullopt;
    }

    CutterContourSectionInput sectionInput;
    sectionInput.sourceFeature = input.featureKey;
    sectionInput.intent = *input.cutExtrude;
    sectionInput.centerline = input.centerline;
    sectionInput.outerRadiusMm = input.outerRadiusMm;
    sectionInput.developedLengthMm = input.developedLengthMm;
    sectionInput.sampleCount = input.sampleCount;

    CutterContourSectionBuilder builder;
    const CutterContourSectionResult section = builder.build(sectionInput);

    OdFootprintCandidate candidate;
    candidate.featureKey = input.featureKey;
    candidate.notchId = input.notchId;
    candidate.sourceLoopId = input.cutExtrude->notchId;
    candidate.source = OdFootprintCandidateSource::CutExtrudeOdSection;
    candidate.materialLoop = section.outerLoop;
    candidate.sourcePointCount = countIntentSegments(*input.cutExtrude);
    candidate.mappedPointCount = section.mappedPointCount;
    candidate.mappingFailureCount = section.mappingFailureCount;
    candidate.fromSketchFallback = isSketchFallbackIntent(*input.cutExtrude);
    candidate.denseGeometryLoopAvailable = denseGeometryLoopAvailable;
    candidate.warnings = section.warnings;
    candidate.valid = section.success && section.outerLoop.materialPoints.size() >= 3;
    candidate.maxSegmentLengthMm = maxMaterialSegmentLength(candidate.materialLoop);
    return candidate;
}

std::optional<OdFootprintCandidate> buildLoopCandidate(const OdFootprintResolverInput& input,
                                                       const NotchLoop& loop,
                                                       bool denseGeometryLoopAvailable) {
    TubeMaterialMapper mapper(input.centerline);

    OdFootprintCandidate candidate;
    candidate.featureKey = input.featureKey;
    candidate.notchId = input.notchId;
    candidate.sourceLoopId = loop.id;
    candidate.source = isOdLoopId(loop.id)
        ? OdFootprintCandidateSource::OdBoundaryLoop
        : (isLegacyLoopId(loop.id) ? OdFootprintCandidateSource::LegacyLoop : OdFootprintCandidateSource::BoundaryLoop);
    candidate.sourcePointCount = static_cast<int>(loop.bentPoints.size());
    candidate.denseGeometryLoopAvailable = denseGeometryLoopAvailable;

    candidate.materialLoop.id = loop.id;
    candidate.materialLoop.sourceFeature = input.featureKey;
    candidate.materialLoop.role = NotchLoopRole::Unknown;
    candidate.materialLoop.bentPoints = loop.bentPoints;

    for (const gp_Pnt& point : loop.bentPoints) {
        const std::optional<MaterialPoint> materialPoint = mapper.bentPointToMaterial(point);
        if (materialPoint) {
            candidate.materialLoop.materialPoints.push_back(*materialPoint);
            candidate.materialLoop.straightPreviewPoints.push_back(mapper.materialToStraightPoint(*materialPoint));
        } else {
            ++candidate.materialLoop.mappingFailureCount;
            candidate.warnings << QStringLiteral("Could not map OD footprint candidate %1 point to tube material coordinates.")
                .arg(loop.id);
        }
    }

    updateMaterialLoopBounds(candidate.materialLoop);
    candidate.mappingFailureCount = candidate.materialLoop.mappingFailureCount;
    candidate.mappedPointCount = static_cast<int>(candidate.materialLoop.materialPoints.size());
    candidate.maxSegmentLengthMm = maxMaterialSegmentLength(candidate.materialLoop);
    candidate.valid = candidate.mappingFailureCount == 0 && candidate.mappedPointCount >= 3;
    return candidate;
}

bool candidateIsDenseGeometryLoop(const OdFootprintCandidate& candidate) {
    return candidate.source != OdFootprintCandidateSource::CutExtrudeOdSection &&
           candidate.mappingFailureCount == 0 &&
           candidate.mappedPointCount >= kDenseGeometryLoopPointThreshold &&
           candidate.valid;
}

void classifyAndScoreCandidate(const OdFootprintResolverInput& input, OdFootprintCandidate& candidate) {
    if (candidate.materialLoop.materialPoints.size() >= 3) {
        OuterSurfaceCutClassifier classifier;
        candidate.cutTopology = classifier.classify({
            input.featureKey,
            candidate.materialLoop,
            input.developedLengthMm,
            input.outerRadiusMm,
            input.innerRadiusMm
        });
        candidate.warnings += candidate.cutTopology.stats.warnings;
        candidate.valid = candidate.valid &&
            candidate.cutTopology.stats.kind != OuterSurfaceCutKind::Unknown &&
            candidate.cutTopology.outerChain.materialPoints.size() >= 3;
    } else {
        candidate.valid = false;
    }
    candidate.score = scoreCandidate(candidate);
}

QString candidateSummary(const OdFootprintCandidate& candidate, const QString& action) {
    return QStringLiteral("OD footprint candidate %1/%2 %3: score %4, mapped %5, failures %6.")
        .arg(candidate.featureKey,
             odFootprintCandidateSourceName(candidate.source),
             action)
        .arg(candidate.score)
        .arg(candidate.mappedPointCount)
        .arg(candidate.mappingFailureCount);
}

} // namespace

QString odFootprintCandidateSourceName(OdFootprintCandidateSource source) {
    switch (source) {
        case OdFootprintCandidateSource::CutExtrudeOdSection:
            return QStringLiteral("cutExtrudeOdSection");
        case OdFootprintCandidateSource::OdBoundaryLoop:
            return QStringLiteral("odBoundaryLoop");
        case OdFootprintCandidateSource::BoundaryLoop:
            return QStringLiteral("boundaryLoop");
        case OdFootprintCandidateSource::LegacyLoop:
            return QStringLiteral("legacyLoop");
    }
    return QStringLiteral("legacyLoop");
}

OdFootprintResolverResult OdFootprintCandidateResolver::resolve(const OdFootprintResolverInput& input) const {
    OdFootprintResolverResult result;

    const bool denseGeometryLoopAvailable = std::any_of(input.loops.begin(), input.loops.end(), [&](const NotchLoop& loop) {
        return loopMatchesFeature(loop, input.featureKey) &&
               static_cast<int>(loop.bentPoints.size()) >= kDenseGeometryLoopPointThreshold;
    });

    if (std::optional<OdFootprintCandidate> cutCandidate =
            buildCutExtrudeCandidate(input, denseGeometryLoopAvailable)) {
        result.candidates.push_back(std::move(*cutCandidate));
    }

    for (const NotchLoop& loop : input.loops) {
        if (!loopMatchesFeature(loop, input.featureKey)) {
            continue;
        }
        if (std::optional<OdFootprintCandidate> loopCandidate =
                buildLoopCandidate(input, loop, denseGeometryLoopAvailable)) {
            result.candidates.push_back(std::move(*loopCandidate));
        }
    }

    if (result.candidates.empty()) {
        result.warnings << QStringLiteral("OD footprint resolver has no candidates for %1.").arg(input.featureKey);
        return result;
    }

    for (OdFootprintCandidate& candidate : result.candidates) {
        classifyAndScoreCandidate(input, candidate);
    }

    const bool hasDenseZeroFailure = std::any_of(
        result.candidates.begin(),
        result.candidates.end(),
        candidateIsDenseGeometryLoop);

    for (OdFootprintCandidate& candidate : result.candidates) {
        if (candidate.fromSketchFallback &&
            candidate.sourcePointCount <= kSparseSketchFallbackPointLimit &&
            hasDenseZeroFailure) {
            candidate.valid = false;
            candidate.warnings << QStringLiteral(
                "Rejected sparse sketch fallback because dense SolidWorks geometry loop mapped cleanly.");
            result.warnings << candidateSummary(candidate, QStringLiteral("rejected"));
        }
        if (candidate.mappingFailureCount > 0 && hasDenseZeroFailure) {
            candidate.valid = false;
            candidate.warnings << QStringLiteral(
                "Rejected candidate because another source mapped with zero failures.");
            result.warnings << candidateSummary(candidate, QStringLiteral("rejected"));
        }
    }

    auto best = std::max_element(
        result.candidates.begin(),
        result.candidates.end(),
        [](const OdFootprintCandidate& a, const OdFootprintCandidate& b) {
            if (a.valid != b.valid) {
                return !a.valid && b.valid;
            }
            return a.score < b.score;
        });

    if (best == result.candidates.end() || !best->valid) {
        result.warnings << QStringLiteral("OD footprint resolver found no valid candidate for %1.").arg(input.featureKey);
        return result;
    }

    result.selected = *best;
    result.success = true;
    result.warnings << candidateSummary(result.selected, QStringLiteral("selected"));
    return result;
}

} // namespace TubeCAD::Export
