#include "StepTubeSegmentGraph.h"

#include <BRepAdaptor_Surface.hxx>
#include <gp_Ax3.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Import {
namespace {

gp_Pnt bendCenterlinePointAt(const TubePrimitive& bend, double u) {
    // u được định nghĩa theo X/Y của mặt gốc, không chỉ theo trục torus.
    const gp_Ax3 frame = BRepAdaptor_Surface(bend.face, Standard_True).Torus().Position();
    const gp_Vec radial =
        gp_Vec(frame.XDirection()) * std::cos(u) +
        gp_Vec(frame.YDirection()) * std::sin(u);
    return frame.Location().Translated(radial * bend.clrMm);
}

double signedSweepThroughMidpoint(const TubePrimitive& bend) {
    const double middle = 0.5 * (bend.uMin + bend.uMax);
    const gp_Pnt start = bendCenterlinePointAt(bend, bend.uMin);
    const gp_Pnt middlePoint = bendCenterlinePointAt(bend, middle);
    const gp_Pnt end = bendCenterlinePointAt(bend, bend.uMax);
    const gp_Vec startRadius(bend.bendCenter, start);
    const gp_Vec middleRadius(bend.bendCenter, middlePoint);
    const gp_Vec endRadius(bend.bendCenter, end);
    const gp_Vec normal(bend.axis.Direction());
    const double firstAngle = std::atan2(
        normal.Dot(startRadius.Crossed(middleRadius)),
        startRadius.Dot(middleRadius));
    const double secondAngle = std::atan2(
        normal.Dot(middleRadius.Crossed(endRadius)),
        middleRadius.Dot(endRadius));
    return firstAngle + secondAngle;
}

bool lineSegmentFromCylinder(const TubePrimitive& primitive,
                             TubeCAD::Tube::ReferenceSegment& segment) {
    if (primitive.face.IsNull()) {
        return false;
    }

    BRepAdaptor_Surface surface(primitive.face, Standard_True);
    const double vStart = surface.FirstVParameter();
    const double vEnd = surface.LastVParameter();
    if (!std::isfinite(vStart) || !std::isfinite(vEnd) ||
        std::abs(vEnd - vStart) <= 1.0e-12) {
        return false;
    }

    const gp_Dir axisDirection = primitive.axis.Direction();
    const gp_Pnt axisOrigin = primitive.axis.Location();
    const gp_Pnt firstPoint =
        axisOrigin.Translated(gp_Vec(axisDirection) * vStart);
    const gp_Pnt secondPoint =
        axisOrigin.Translated(gp_Vec(axisDirection) * vEnd);
    if (vStart <= vEnd) {
        segment.startPoint = firstPoint;
        segment.endPoint = secondPoint;
        segment.startTangent = axisDirection;
        segment.endTangent = axisDirection;
    } else {
        segment.startPoint = secondPoint;
        segment.endPoint = firstPoint;
        segment.startTangent = gp_Dir(
            -axisDirection.X(), -axisDirection.Y(), -axisDirection.Z());
        segment.endTangent = segment.startTangent;
    }
    segment.lengthMm = segment.startPoint.Distance(segment.endPoint);
    return std::isfinite(segment.lengthMm) && segment.lengthMm > 1.0e-12;
}

bool tangentsContinuous(const gp_Dir& left,
                        const gp_Dir& right,
                        double toleranceDeg) {
    const double limit = std::cos(toleranceDeg * M_PI / 180.0);
    return gp_Vec(left).Dot(gp_Vec(right)) >= limit;
}

bool sameLineSupport(const TubeCAD::Tube::ReferenceSegment& left,
                     const TubeCAD::Tube::ReferenceSegment& right,
                     double toleranceMm,
                     double tangentContinuityDeg) {
    if (!tangentsContinuous(left.startTangent, right.startTangent,
                            tangentContinuityDeg)) {
        return false;
    }
    const gp_Vec offset(left.startPoint, right.startPoint);
    if (offset.Crossed(gp_Vec(left.startTangent)).Magnitude() > toleranceMm) {
        return false;
    }
    const double candidateStart = offset.Dot(gp_Vec(left.startTangent));
    const double candidateEnd =
        gp_Vec(left.startPoint, right.endPoint).Dot(gp_Vec(left.startTangent));
    return candidateEnd >= -toleranceMm &&
           candidateStart <= left.lengthMm + toleranceMm;
}

void mergeLineSegments(TubeCAD::Tube::ReferenceSegment& target,
                       const TubeCAD::Tube::ReferenceSegment& candidate) {
    const gp_Vec direction(target.startTangent);
    const gp_Pnt base = target.startPoint;
    const double candidateStart =
        gp_Vec(base, candidate.startPoint).Dot(direction);
    const double candidateEnd =
        gp_Vec(base, candidate.endPoint).Dot(direction);
    const double startOffset = std::min(0.0, candidateStart);
    const double endOffset = std::max(target.lengthMm, candidateEnd);
    target.startPoint = base.Translated(direction * startOffset);
    target.endPoint = base.Translated(direction * endOffset);
    target.startTangent = gp_Dir(direction);
    target.endTangent = target.startTangent;
    target.lengthMm = endOffset - startOffset;
    target.sourceFaceIndices.insert(target.sourceFaceIndices.end(),
        candidate.sourceFaceIndices.begin(), candidate.sourceFaceIndices.end());
}

bool canAppend(const TubeCAD::Tube::ReferenceSegment& last,
               const TubeCAD::Tube::ReferenceSegment& candidate,
               const TubeCAD::Tube::ToleranceProfile& tolerance) {
    return last.endPoint.Distance(candidate.startPoint) <= tolerance.endpointJoinMm &&
           tangentsContinuous(last.endTangent, candidate.startTangent,
                              tolerance.tangentContinuityDeg);
}

bool canPrepend(const TubeCAD::Tube::ReferenceSegment& first,
                const TubeCAD::Tube::ReferenceSegment& candidate,
                const TubeCAD::Tube::ToleranceProfile& tolerance) {
    return candidate.endPoint.Distance(first.startPoint) <= tolerance.endpointJoinMm &&
           tangentsContinuous(candidate.endTangent, first.startTangent,
                              tolerance.tangentContinuityDeg);
}

} // namespace

SegmentChainResult StepTubeSegmentGraph::build(
    const TubeRecognitionResult& recognition,
    const TubeCAD::Tube::ToleranceProfile& tol) const {
    SegmentChainResult result;
    if (recognition.odPrimitives.empty()) {
        result.errorMessage = QStringLiteral(
            "Cannot build a segment chain without recognized OD primitives.");
        return result;
    }

    std::vector<TubeCAD::Tube::ReferenceSegment> physicalSegments;
    for (const TubePrimitive& primitive : recognition.odPrimitives) {
        TubeCAD::Tube::ReferenceSegment segment;
        segment.sourceFaceIndices.push_back(primitive.faceIndex);
        if (primitive.kind == TubePrimitiveKind::BendOd) {
            segment.type = TubeCAD::Tube::ReferenceSegmentType::Arc;
            segment.bendCenter = primitive.bendCenter;
            segment.clrMm = primitive.clrMm;
            segment.signedSweepRad = signedSweepThroughMidpoint(primitive);
            if (!std::isfinite(segment.signedSweepRad) ||
                std::abs(segment.signedSweepRad) <= 1.0e-12 ||
                !std::isfinite(segment.clrMm) || segment.clrMm <= 0.0) {
                result.errorMessage = QStringLiteral(
                    "Recognized bend has an invalid signed sweep or CLR.");
                return result;
            }
            segment.bendPlaneNormal = gp_Dir(primitive.axis.Direction());
            if (segment.signedSweepRad < 0.0) {
                segment.signedSweepRad = -segment.signedSweepRad;
                segment.bendPlaneNormal.Reverse();
            }
            segment.startPoint =
                bendCenterlinePointAt(primitive, primitive.uMin);
            segment.endPoint =
                bendCenterlinePointAt(primitive, primitive.uMax);
            const gp_Vec startRadius(primitive.bendCenter, segment.startPoint);
            const gp_Vec endRadius(primitive.bendCenter, segment.endPoint);
            const gp_Vec normal(segment.bendPlaneNormal);
            segment.startTangent = gp_Dir(normal.Crossed(startRadius));
            segment.endTangent = gp_Dir(normal.Crossed(endRadius));
            segment.lengthMm = segment.clrMm * segment.signedSweepRad;
        } else if (primitive.kind == TubePrimitiveKind::StraightOd) {
            segment.type = TubeCAD::Tube::ReferenceSegmentType::Line;
            if (!lineSegmentFromCylinder(primitive, segment)) {
                result.errorMessage = QStringLiteral(
                    "Straight primitive has invalid cylindrical extents.");
                return result;
            }
        } else {
            continue;
        }

        if (segment.type == TubeCAD::Tube::ReferenceSegmentType::Line) {
            auto existing = std::find_if(
                physicalSegments.begin(), physicalSegments.end(),
                [&segment, &tol](const auto& current) {
                    return current.type == TubeCAD::Tube::ReferenceSegmentType::Line &&
                           sameLineSupport(current, segment,
                                           tol.endpointJoinMm,
                                           tol.tangentContinuityDeg);
                });
            if (existing != physicalSegments.end()) {
                mergeLineSegments(*existing, segment);
                continue;
            }
        }
        physicalSegments.push_back(std::move(segment));
    }

    if (physicalSegments.empty()) {
        result.errorMessage = QStringLiteral("No supported reference segments were built.");
        return result;
    }

    result.orderedSegments.push_back(std::move(physicalSegments.front()));
    physicalSegments.erase(physicalSegments.begin());
    while (!physicalSegments.empty()) {
        bool attached = false;
        for (auto candidate = physicalSegments.begin();
             candidate != physicalSegments.end(); ++candidate) {
            if (canAppend(result.orderedSegments.back(), *candidate, tol)) {
                result.orderedSegments.push_back(std::move(*candidate));
                physicalSegments.erase(candidate);
                attached = true;
                break;
            }
            if (canPrepend(result.orderedSegments.front(), *candidate, tol)) {
                result.orderedSegments.insert(
                    result.orderedSegments.begin(), std::move(*candidate));
                physicalSegments.erase(candidate);
                attached = true;
                break;
            }
        }
        if (!attached) {
            result.ambiguous = true;
            result.errorMessage = QStringLiteral(
                "Recognized OD primitives do not form one unambiguous connected chain.");
            result.orderedSegments.clear();
            return result;
        }
    }

    double accumulated = 0.0;
    for (auto& segment : result.orderedSegments) {
        segment.sStartMm = accumulated;
        accumulated += segment.lengthMm;
        segment.sEndMm = accumulated;
    }
    result.totalLengthMm = accumulated;
    result.success = true;
    return result;
}

} // namespace TubeCAD::Import
