#include "DevelopedCenterline.h"

#include <gp_Ax1.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Export {
namespace {

constexpr double kTwoPi = 2.0 * M_PI;
constexpr double kArcSweepToleranceRad = 1.0e-9;

double clampS(double value, double minValue, double maxValue) {
    return std::max(minValue, std::min(value, maxValue));
}

gp_Vec safeDirection(const gp_Pnt& from, const gp_Pnt& to) {
    gp_Vec direction(from, to);
    if (direction.Magnitude() <= kDistanceToleranceMm) {
        return gp_Vec(1, 0, 0);
    }
    direction.Normalize();
    return direction;
}

gp_Pnt interpolateLine(const gp_Pnt& start, const gp_Pnt& end, double fraction) {
    gp_Vec delta(start, end);
    return start.Translated(delta * fraction);
}

gp_Pnt rotatePoint(const DevelopedSegment& segment, double angleRad) {
    gp_Trsf rotation;
    rotation.SetRotation(gp_Ax1(segment.center, segment.arcNormal), angleRad);
    return segment.p1.Transformed(rotation);
}

gp_Vec rotateVector(const DevelopedSegment& segment, const gp_Vec& vector, double angleRad) {
    gp_Trsf rotation;
    rotation.SetRotation(gp_Ax1(segment.center, segment.arcNormal), angleRad);
    return vector.Transformed(rotation);
}

gp_Vec removeProjection(gp_Vec vector, const gp_Vec& direction) {
    gp_Vec projection = direction;
    projection.Multiply(vector.Dot(direction));
    vector.Subtract(projection);
    return vector;
}

TubeFrame frameFromTangentAndNormal(const gp_Pnt& origin,
                                    gp_Vec tangent,
                                    gp_Vec normal) {
    tangent.Normalize();
    normal = removeProjection(normal, tangent);
    if (normal.Magnitude() <= kDistanceToleranceMm) {
        gp_Vec reference(0, 1, 0);
        if (std::abs(tangent.Dot(reference)) > 0.99) {
            reference = gp_Vec(0, 0, 1);
        }
        normal = removeProjection(reference, tangent);
    }
    normal.Normalize();

    gp_Vec binormal = tangent.Crossed(normal);
    binormal.Normalize();

    TubeFrame frame;
    frame.origin = origin;
    frame.tangent = gp_Dir(tangent);
    frame.normal = gp_Dir(normal);
    frame.binormal = gp_Dir(binormal);
    return frame;
}

TubeFrame makeLineFrame(const gp_Pnt& origin,
                        const gp_Vec& tangent,
                        const std::optional<TubeFrame>& previousFrame) {
    if (previousFrame.has_value()) {
        gp_Vec normal(previousFrame->normal);
        normal = removeProjection(normal, tangent);
        if (normal.Magnitude() > kDistanceToleranceMm) {
            return frameFromTangentAndNormal(origin, tangent, normal);
        }

        gp_Vec binormal(previousFrame->binormal);
        binormal = removeProjection(binormal, tangent);
        if (binormal.Magnitude() > kDistanceToleranceMm) {
            return frameFromTangentAndNormal(origin, tangent, binormal);
        }
    }

    return frameFromTangentAndNormal(origin, tangent, gp_Vec(0, 1, 0));
}

TubeFrame makeArcFrame(const DevelopedSegment& segment, const gp_Pnt& origin) {
    gp_Vec radial(segment.center, origin);
    radial.Normalize();

    gp_Vec tangent = gp_Vec(segment.arcNormal).Crossed(radial);
    if (segment.signedSweepRad < 0) {
        tangent.Reverse();
    }
    tangent.Normalize();

    return frameFromTangentAndNormal(origin, tangent, radial);
}

TubeFrame makeArcFrameFromStart(const DevelopedSegment& segment,
                                const gp_Pnt& origin,
                                double angleRad) {
    return frameFromTangentAndNormal(
        origin,
        rotateVector(segment, gp_Vec(segment.startFrame.tangent), angleRad),
        rotateVector(segment, gp_Vec(segment.startFrame.normal), angleRad));
}

TubeFrame makeArcStartFrame(const DevelopedSegment& segment,
                            const std::optional<TubeFrame>& previousFrame) {
    const TubeFrame defaultFrame = makeArcFrame(segment, segment.p1);
    if (!previousFrame.has_value()) {
        return defaultFrame;
    }

    gp_Vec normal(previousFrame->normal);
    gp_Vec tangent(defaultFrame.tangent);
    normal = removeProjection(normal, tangent);
    if (normal.Magnitude() <= kDistanceToleranceMm) {
        normal = gp_Vec(defaultFrame.normal);
    }

    return frameFromTangentAndNormal(segment.p1, tangent, normal);
}

std::optional<gp_Pnt> pointOnSegment(const DevelopedSegment& segment, double sMm) {
    if (segment.lengthMm <= kDistanceToleranceMm) {
        return std::nullopt;
    }

    const double fraction = clampS((sMm - segment.sStartMm) / segment.lengthMm, 0.0, 1.0);
    if (segment.type == DevelopedSegmentType::Line) {
        return interpolateLine(segment.p1, segment.p2, fraction);
    }

    return rotatePoint(segment, segment.signedSweepRad * fraction);
}

double signedAngleFromStart(const DevelopedSegment& segment, gp_Vec target) {
    gp_Vec start(segment.center, segment.p1);
    start.Normalize();
    target.Normalize();

    return std::atan2(gp_Vec(segment.arcNormal).Dot(start.Crossed(target)),
                      start.Dot(target));
}

double clampAngleToSweep(double angle, double sweep) {
    if (sweep >= 0) {
        while (angle < 0) {
            angle += kTwoPi;
        }
        while (angle > kTwoPi) {
            angle -= kTwoPi;
        }
        return clampS(angle, 0.0, sweep);
    }

    while (angle > 0) {
        angle -= kTwoPi;
    }
    while (angle < -kTwoPi) {
        angle += kTwoPi;
    }
    return clampS(angle, sweep, 0.0);
}

} // namespace

bool DevelopedCenterline::buildFromTube(const TubeMember& tube) {
    return buildFromSegments(tube.builderSegments);
}

bool DevelopedCenterline::buildFromSegments(const std::vector<CenterlineSegment>& segments) {
    m_segments.clear();
    m_bendZones.clear();
    m_totalLengthMm = 0;

    if (segments.empty()) {
        return false;
    }

    for (const CenterlineSegment& segment : segments) {
        const bool ok = segment.type == CenterlineSegmentType::Line
            ? appendLine(segment)
            : appendArc(segment);
        if (!ok) {
            m_segments.clear();
            m_bendZones.clear();
            m_totalLengthMm = 0;
            return false;
        }
    }

    if (m_totalLengthMm <= kDistanceToleranceMm) {
        m_segments.clear();
        m_bendZones.clear();
        m_totalLengthMm = 0;
        return false;
    }

    return true;
}

std::optional<gp_Pnt> DevelopedCenterline::pointAt(double sMm) const {
    if (m_segments.empty() || !std::isfinite(sMm) || sMm < -kDistanceToleranceMm ||
        sMm > m_totalLengthMm + kDistanceToleranceMm) {
        return std::nullopt;
    }

    const double clampedS = clampS(sMm, 0.0, m_totalLengthMm);
    for (const DevelopedSegment& segment : m_segments) {
        if (clampedS <= segment.sEndMm + kDistanceToleranceMm) {
            return pointOnSegment(segment, clampedS);
        }
    }

    return pointOnSegment(m_segments.back(), clampedS);
}

std::optional<TubeFrame> DevelopedCenterline::frameAt(double sMm) const {
    if (m_segments.empty() || !std::isfinite(sMm) || sMm < -kDistanceToleranceMm ||
        sMm > m_totalLengthMm + kDistanceToleranceMm) {
        return std::nullopt;
    }

    const double clampedS = clampS(sMm, 0.0, m_totalLengthMm);
    for (const DevelopedSegment& segment : m_segments) {
        if (clampedS > segment.sEndMm + kDistanceToleranceMm) {
            continue;
        }

        std::optional<gp_Pnt> origin = pointOnSegment(segment, clampedS);
        if (!origin.has_value()) {
            return std::nullopt;
        }

        if (segment.type == DevelopedSegmentType::Line) {
            TubeFrame frame = segment.startFrame;
            frame.origin = *origin;
            return frame;
        }

        const double localS = clampedS - segment.sStartMm;
        const double angle = segment.signedSweepRad >= 0
            ? localS / segment.radiusMm
            : -localS / segment.radiusMm;
        return makeArcFrameFromStart(segment, *origin, angle);
    }

    return std::nullopt;
}

std::optional<gp_Pnt> DevelopedCenterline::pointAt(double sMm, double allowedOverhangMm) const {
    const auto frame = frameAt(sMm, allowedOverhangMm);
    if (!frame) {
        return std::nullopt;
    }
    return frame->origin;
}

std::optional<TubeFrame> DevelopedCenterline::frameAt(double sMm, double allowedOverhangMm) const {
    if (m_segments.empty() || !std::isfinite(sMm) ||
        !std::isfinite(allowedOverhangMm) || allowedOverhangMm < 0.0) {
        return std::nullopt;
    }

    // Giữ quy tắc snap của API cũ bên trong miền, kể cả sai số ở endpoint.
    if (sMm >= -kDistanceToleranceMm && sMm <= m_totalLengthMm + kDistanceToleranceMm) {
        return frameAt(sMm);
    }

    const bool beforeStart = sMm < 0.0;
    const double offset = beforeStart ? sMm : sMm - m_totalLengthMm;
    const DevelopedSegment& segment = beforeStart ? m_segments.front() : m_segments.back();
    if (std::abs(offset) - allowedOverhangMm > kDistanceToleranceMm ||
        segment.type != DevelopedSegmentType::Line) {
        return std::nullopt;
    }

    TubeFrame frame = beforeStart ? segment.startFrame : segment.endFrame;
    frame.origin.Translate(gp_Vec(frame.tangent) * offset);
    return frame;
}

std::optional<double> DevelopedCenterline::projectPointToS(const gp_Pnt& point) const {
    if (m_segments.empty()) {
        return std::nullopt;
    }

    double bestDistance = std::numeric_limits<double>::max();
    double bestS = 0;

    for (const DevelopedSegment& segment : m_segments) {
        double candidateS = segment.sStartMm;

        if (segment.type == DevelopedSegmentType::Line) {
            gp_Vec line(segment.p1, segment.p2);
            const double lengthSquared = line.SquareMagnitude();
            if (lengthSquared <= kDistanceToleranceMm * kDistanceToleranceMm) {
                continue;
            }

            const double u = clampS(gp_Vec(segment.p1, point).Dot(line) / lengthSquared,
                                    0.0,
                                    1.0);
            candidateS = segment.sStartMm + u * segment.lengthMm;
        } else {
            gp_Vec radial(segment.center, point);
            const gp_Vec normal(segment.arcNormal);
            radial = removeProjection(radial, normal);

            if (radial.Magnitude() <= kDistanceToleranceMm) {
                radial = gp_Vec(segment.center, segment.p1);
            }
            radial.Normalize();

            const double angle = clampAngleToSweep(signedAngleFromStart(segment, radial),
                                                   segment.signedSweepRad);
            candidateS = segment.sStartMm + std::abs(angle) * segment.radiusMm;
        }

        std::optional<gp_Pnt> candidatePoint = pointOnSegment(segment, candidateS);
        if (!candidatePoint.has_value()) {
            continue;
        }

        const double distance = point.Distance(*candidatePoint);
        if (distance < bestDistance) {
            bestDistance = distance;
            bestS = candidateS;
        }
    }

    return bestS;
}

bool DevelopedCenterline::appendLine(const CenterlineSegment& s) {
    const double length = s.p1.Distance(s.p2);
    if (length <= kDistanceToleranceMm) {
        return false;
    }

    DevelopedSegment segment;
    segment.type = DevelopedSegmentType::Line;
    segment.sStartMm = m_totalLengthMm;
    segment.lengthMm = length;
    segment.sEndMm = segment.sStartMm + length;
    segment.p1 = s.p1;
    segment.p2 = s.p2;

    std::optional<TubeFrame> previousFrame;
    if (!m_segments.empty()) {
        previousFrame = m_segments.back().endFrame;
    }

    const gp_Vec tangent = safeDirection(segment.p1, segment.p2);
    segment.startFrame = makeLineFrame(segment.p1, tangent, previousFrame);
    segment.endFrame = segment.startFrame;
    segment.endFrame.origin = segment.p2;

    m_totalLengthMm = segment.sEndMm;
    m_segments.push_back(segment);
    return true;
}

bool DevelopedCenterline::appendArc(const CenterlineSegment& s) {
    if (s.radius <= kDistanceToleranceMm) {
        return false;
    }

    const double startRadius = s.center.Distance(s.p1);
    const double midRadius = s.center.Distance(s.p2);
    const double endRadius = s.center.Distance(s.p3);
    if (startRadius <= kDistanceToleranceMm || midRadius <= kDistanceToleranceMm ||
        endRadius <= kDistanceToleranceMm) {
        return false;
    }

    const double radiusTolerance = std::max(0.25, s.radius * 0.005);
    const gp_Vec normal(s.normal);
    const double planeTolerance = std::max(0.01, s.radius * 1.0e-4);
    if (std::abs(normal.Dot(gp_Vec(s.center, s.p1))) > planeTolerance ||
        std::abs(normal.Dot(gp_Vec(s.center, s.p2))) > planeTolerance ||
        std::abs(normal.Dot(gp_Vec(s.center, s.p3))) > planeTolerance) {
        return false;
    }

    if (std::abs(startRadius - s.radius) > radiusTolerance ||
        std::abs(midRadius - startRadius) > radiusTolerance ||
        std::abs(endRadius - startRadius) > radiusTolerance) {
        return false;
    }

    const double sweep = arcSweepThroughMidpoint(s);
    if (std::abs(sweep) <= kArcSweepToleranceRad ||
        std::abs(sweep) >= kTwoPi - kArcSweepToleranceRad) {
        return false;
    }

    const double radius = startRadius;
    const double length = std::abs(radius * sweep);
    if (length <= kDistanceToleranceMm) {
        return false;
    }

    DevelopedSegment segment;
    segment.type = DevelopedSegmentType::Arc;
    segment.sStartMm = m_totalLengthMm;
    segment.lengthMm = length;
    segment.sEndMm = segment.sStartMm + length;
    segment.p1 = s.p1;
    segment.p2 = s.p2;
    segment.p3 = s.p3;
    segment.center = s.center;
    segment.arcNormal = s.normal;
    segment.radiusMm = radius;
    segment.signedSweepRad = sweep;

    std::optional<TubeFrame> previousFrame;
    if (!m_segments.empty()) {
        previousFrame = m_segments.back().endFrame;
    }
    segment.startFrame = makeArcStartFrame(segment, previousFrame);
    segment.endFrame = makeArcFrameFromStart(
        segment,
        rotatePoint(segment, segment.signedSweepRad),
        segment.signedSweepRad);

    BendZone bend;
    bend.id = QStringLiteral("bend_%1").arg(m_bendZones.size() + 1);
    bend.sStartMm = segment.sStartMm;
    bend.sEndMm = segment.sEndMm;
    bend.bendAngleDeg = std::abs(sweep) * 180.0 / M_PI;
    bend.radiusMm = radius;

    m_totalLengthMm = segment.sEndMm;
    m_segments.push_back(segment);
    m_bendZones.push_back(bend);
    return true;
}

double DevelopedCenterline::arcSweepThroughMidpoint(const CenterlineSegment& s) const {
    gp_Vec v1(s.center, s.p1);
    gp_Vec v2(s.center, s.p3);
    gp_Vec vm(s.center, s.p2);
    const gp_Dir normal = s.normal;

    double angle = std::atan2(gp_Vec(normal).Dot(v1.Crossed(v2)), v1.Dot(v2));
    if (angle < 0) {
        angle += kTwoPi;
    }

    double midAngle = std::atan2(gp_Vec(normal).Dot(v1.Crossed(vm)), v1.Dot(vm));
    if (midAngle < 0) {
        midAngle += kTwoPi;
    }

    if (midAngle <= angle + 1.0e-9) {
        return angle;
    }

    return angle - kTwoPi;
}

} // namespace TubeCAD::Export
