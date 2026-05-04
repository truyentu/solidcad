#include "SolidWorksTubePayloadConverter.h"

#include <core/occt/TubeBuilder.h>

#include <utility>
#include <vector>

namespace TubeCAD::Import::SolidWorks {

namespace {

constexpr double kSegmentConnectToleranceMm = 0.1;

gp_Pnt segmentStart(const CenterlineSegment& segment) {
    return segment.p1;
}

gp_Pnt segmentEnd(const CenterlineSegment& segment) {
    return segment.type == CenterlineSegmentType::Arc ? segment.p3 : segment.p2;
}

bool pointsConnect(const gp_Pnt& a, const gp_Pnt& b) {
    return a.Distance(b) <= kSegmentConnectToleranceMm;
}

CenterlineSegment reversedSegment(CenterlineSegment segment) {
    if (segment.type == CenterlineSegmentType::Arc) {
        std::swap(segment.p1, segment.p3);
    } else {
        std::swap(segment.p1, segment.p2);
    }
    return segment;
}

std::optional<std::vector<CenterlineSegment>> orderConnectedSegments(
    const std::vector<CenterlineSegment>& input,
    QString& errorMessage) {
    if (input.empty()) {
        errorMessage = QStringLiteral("SolidWorks payload centerline is empty.");
        return std::nullopt;
    }

    size_t startIndex = 0;
    bool reverseStart = false;
    bool foundEndpointStart = false;
    for (size_t i = 0; i < input.size() && !foundEndpointStart; ++i) {
        const gp_Pnt candidates[2] = {segmentStart(input[i]), segmentEnd(input[i])};
        for (int endpoint = 0; endpoint < 2 && !foundEndpointStart; ++endpoint) {
            int matchCount = 0;
            for (size_t j = 0; j < input.size(); ++j) {
                if (i == j) {
                    continue;
                }
                if (pointsConnect(candidates[endpoint], segmentStart(input[j])) ||
                    pointsConnect(candidates[endpoint], segmentEnd(input[j]))) {
                    ++matchCount;
                }
            }
            if (matchCount == 0) {
                startIndex = i;
                reverseStart = endpoint == 1;
                foundEndpointStart = true;
            }
        }
    }

    std::vector<bool> used(input.size(), false);
    std::vector<CenterlineSegment> ordered;
    ordered.reserve(input.size());

    ordered.push_back(reverseStart ? reversedSegment(input[startIndex]) : input[startIndex]);
    used[startIndex] = true;

    while (ordered.size() < input.size()) {
        const gp_Pnt currentEnd = segmentEnd(ordered.back());
        bool appended = false;
        for (size_t i = 0; i < input.size(); ++i) {
            if (used[i]) {
                continue;
            }

            if (pointsConnect(currentEnd, segmentStart(input[i]))) {
                ordered.push_back(input[i]);
                used[i] = true;
                appended = true;
                break;
            }

            if (pointsConnect(currentEnd, segmentEnd(input[i]))) {
                ordered.push_back(reversedSegment(input[i]));
                used[i] = true;
                appended = true;
                break;
            }
        }

        if (!appended) {
            errorMessage = QStringLiteral("SolidWorks payload centerline segments are not connected in a single chain.");
            return std::nullopt;
        }
    }

    return ordered;
}

QString cutterSegmentTypeName(PayloadCutterSegmentType type) {
    switch (type) {
        case PayloadCutterSegmentType::Line:
            return QStringLiteral("line");
        case PayloadCutterSegmentType::Arc:
            return QStringLiteral("arc");
        case PayloadCutterSegmentType::SplinePolyline:
            return QStringLiteral("splinePolyline");
        case PayloadCutterSegmentType::Circle:
            return QStringLiteral("circle");
    }
    return QStringLiteral("line");
}

} // namespace

std::optional<TubeMember> SolidWorksTubePayloadConverter::toTubeMember(
    const SolidWorksTubePayload& payload,
    const TopoDS_Shape& trimmedShape,
    QString& errorMessage) const {
    errorMessage.clear();

    if (payload.outerDiameterMm <= 0.0 ||
        payload.wallThicknessMm <= 0.0 ||
        payload.wallThicknessMm >= payload.outerDiameterMm * 0.5) {
        errorMessage = QStringLiteral("Invalid tube dimensions in SolidWorks payload.");
        return std::nullopt;
    }

    if (payload.segments.empty()) {
        errorMessage = QStringLiteral("SolidWorks payload centerline is empty.");
        return std::nullopt;
    }

    TubeMember tube;
    tube.id = payload.tubeId;
    tube.name = payload.tubeName.isEmpty() ? QStringLiteral("SolidWorks Tube") : payload.tubeName;
    tube.outerDiameter = payload.outerDiameterMm;
    tube.wallThickness = payload.wallThicknessMm;
    tube.isBuilt = true;
    tube.isTrimmed = true;
    tube.solidShape = trimmedShape;
    tube.trimmedShape = trimmedShape;

    std::vector<CenterlineSegment> convertedSegments;
    convertedSegments.reserve(payload.segments.size());

    for (const PayloadSegment& payloadSegment : payload.segments) {
        CenterlineSegment segment;
        if (payloadSegment.type == PayloadSegmentType::Line) {
            segment.type = CenterlineSegmentType::Line;
            segment.p1 = payloadSegment.p1;
            segment.p2 = payloadSegment.p2;
        } else {
            segment.type = CenterlineSegmentType::Arc;
            segment.p1 = payloadSegment.p1;
            segment.p2 = payloadSegment.p2;
            segment.p3 = payloadSegment.p3;
            segment.center = payloadSegment.center;
            segment.normal = payloadSegment.normal;
            segment.radius = payloadSegment.radiusMm;
        }
        convertedSegments.push_back(segment);
    }

    auto orderedSegments = orderConnectedSegments(convertedSegments, errorMessage);
    if (!orderedSegments) {
        return std::nullopt;
    }
    tube.builderSegments = *orderedSegments;

    for (const PayloadNotch& payloadNotch : payload.notches) {
        const std::vector<PayloadNotchBoundaryLoop>& preferredLoops =
            payloadNotch.odBoundaryLoops.empty()
                ? payloadNotch.boundaryLoops
                : payloadNotch.odBoundaryLoops;

        for (const PayloadNotchBoundaryLoop& payloadLoop : preferredLoops) {
            if (payloadLoop.points.size() < 3) {
                errorMessage = QStringLiteral("SolidWorks notch %1 boundary loop must contain at least three points.")
                    .arg(payloadNotch.id);
                return std::nullopt;
            }

            TubeNotchBoundaryLoop tubeLoop;
            tubeLoop.id = payloadLoop.id.isEmpty()
                ? QStringLiteral("%1_loop").arg(payloadNotch.id)
                : payloadLoop.id;
            tubeLoop.sourceFeature = payloadNotch.sourceFeature.isEmpty()
                ? payloadNotch.id
                : payloadNotch.sourceFeature;
            tubeLoop.extraction = payloadLoop.extraction;
            tubeLoop.points = payloadLoop.points;
            tube.explicitNotchLoops.push_back(tubeLoop);
        }

        if (!payloadNotch.odBoundaryLoops.empty()) {
            for (const PayloadNotchBoundaryLoop& payloadLoop : payloadNotch.boundaryLoops) {
                if (payloadLoop.points.size() < 3) {
                    continue;
                }

                TubeNotchBoundaryLoop tubeLoop;
                tubeLoop.id = payloadLoop.id.isEmpty()
                    ? QStringLiteral("%1_legacy_loop").arg(payloadNotch.id)
                    : QStringLiteral("%1__legacy").arg(payloadLoop.id);
                tubeLoop.sourceFeature = payloadNotch.sourceFeature.isEmpty()
                    ? payloadNotch.id
                    : payloadNotch.sourceFeature;
                tubeLoop.extraction = QStringLiteral("legacyFallback:%1").arg(payloadLoop.extraction);
                tubeLoop.points = payloadLoop.points;
                tube.explicitNotchLoops.push_back(tubeLoop);
            }
        }

        if (payloadNotch.cutExtrude.available && !payloadNotch.cutExtrude.contours.empty()) {
            TubeCutExtrudeIntent intent;
            intent.notchId = payloadNotch.id;
            intent.sourceFeature = payloadNotch.sourceFeature.isEmpty()
                ? payloadNotch.id
                : payloadNotch.sourceFeature;
            intent.sourceSolidWorksFeature = payloadNotch.cutExtrude.sourceSolidWorksFeature;
            intent.endCondition = payloadNotch.cutExtrude.endCondition;
            intent.depthMm = payloadNotch.cutExtrude.depthMm;
            intent.direction = payloadNotch.cutExtrude.direction;
            intent.warning = payloadNotch.cutExtrude.warning;

            for (const PayloadCutterContour& payloadContour : payloadNotch.cutExtrude.contours) {
                TubeCutterContour contour;
                contour.id = payloadContour.id;
                contour.sourceSketch = payloadContour.sourceSketch;
                contour.closed = payloadContour.closed;
                for (const PayloadCutterSegment& payloadSegment : payloadContour.segments) {
                    TubeCutterSegment segment;
                    segment.type = cutterSegmentTypeName(payloadSegment.type);
                    segment.p1 = payloadSegment.p1;
                    segment.p2 = payloadSegment.p2;
                    segment.p3 = payloadSegment.p3;
                    segment.center = payloadSegment.center;
                    segment.normal = payloadSegment.normal;
                    segment.radiusMm = payloadSegment.radiusMm;
                    segment.points = payloadSegment.points;
                    contour.segments.push_back(segment);
                }
                intent.contours.push_back(contour);
            }
            tube.explicitCutExtrudes.push_back(intent);
        }
    }

    return tube;
}

} // namespace TubeCAD::Import::SolidWorks
