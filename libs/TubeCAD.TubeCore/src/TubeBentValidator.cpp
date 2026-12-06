// libs/TubeCAD.TubeCore/src/TubeBentValidator.cpp
#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::TubeCore {

namespace {

constexpr double kRadToDeg = 180.0 / M_PI;
constexpr double kLenEps = 1e-6;
constexpr double kAngleEps = 1e-4;

bool isFiniteVec(const Eigen::Vector3d& v) noexcept
{
    return std::isfinite(v.x()) && std::isfinite(v.y()) && std::isfinite(v.z());
}

double computeDihedralDeg(const Eigen::Vector3d& prevNormal,
                          const Eigen::Vector3d& curNormal,
                          const Eigen::Vector3d& axisDir) noexcept
{
    const double sinTerm = prevNormal.cross(curNormal).dot(axisDir);
    const double cosTerm = prevNormal.dot(curNormal);
    double deg = std::atan2(sinTerm, cosTerm) * kRadToDeg;
    if (std::abs(deg) < 1e-9) deg = 0.0;
    return deg;
}

} // namespace

BentTubeValidationReport BentTubeValidator::validate(const BentTubeSpec& spec)
{
    BentTubeValidationReport report;

    auto failInvalid = [&](const QString& code, const QString& msg) {
        report.valid = false;
        report.errorCode = code;
        report.message = msg;
        return report;
    };

    if (spec.piPoints.size() < 2) {
        return failInvalid(
            QStringLiteral("ERR_INVALID_GEOMETRY"),
            QStringLiteral("BentTube requires at least 2 centerline PI points."));
    }
    if (!std::isfinite(spec.outerDiameterMm) || !std::isfinite(spec.wallThicknessMm) ||
        !std::isfinite(spec.clrMm) || !std::isfinite(spec.minClampLengthMm) ||
        !std::isfinite(spec.maxBendAngleDeg)) {
        return failInvalid(
            QStringLiteral("ERR_INVALID_GEOMETRY"),
            QStringLiteral("BentTube dimensions must be finite."));
    }
    if (spec.outerDiameterMm <= 0.0 || spec.wallThicknessMm <= 0.0 ||
        2.0 * spec.wallThicknessMm >= spec.outerDiameterMm - kLenEps) {
        return failInvalid(
            QStringLiteral("ERR_INVALID_GEOMETRY"),
            QStringLiteral("Invalid tube OD/wall dimensions (2*wall must be less than OD)."));
    }
    if (spec.minClampLengthMm < 0.0 || spec.maxBendAngleDeg <= 0.0 || spec.maxBendAngleDeg > 360.0) {
        return failInvalid(
            QStringLiteral("ERR_INVALID_GEOMETRY"),
            QStringLiteral("Invalid minClampLengthMm or maxBendAngleDeg."));
    }

    for (const Eigen::Vector3d& pt : spec.piPoints) {
        if (!isFiniteVec(pt)) {
            return failInvalid(
                QStringLiteral("ERR_INVALID_GEOMETRY"),
                QStringLiteral("BentTube contains non-finite PI point coordinates."));
        }
    }

    for (std::size_t j = 0; j + 1 < spec.piPoints.size(); ++j) {
        if ((spec.piPoints[j + 1] - spec.piPoints[j]).norm() <= 1e-4) {
            return failInvalid(
                QStringLiteral("ERR_INVALID_GEOMETRY"),
                QStringLiteral("Consecutive PI points %1 and %2 are coincident.")
                    .arg(static_cast<int>(j))
                    .arg(static_cast<int>(j + 1)));
        }
    }

    // Merge consecutive forward-collinear PI legs before setback & Min Clamp checks
    // so intermediate collinear PI points never cause false clamp or overlap errors.
    std::vector<Eigen::Vector3d> effectivePts;
    effectivePts.reserve(spec.piPoints.size());
    effectivePts.push_back(spec.piPoints[0]);
    effectivePts.push_back(spec.piPoints[1]);
    for (std::size_t i = 2; i < spec.piPoints.size(); ++i) {
        const Eigen::Vector3d u = (effectivePts.back() - effectivePts[effectivePts.size() - 2]).normalized();
        const Eigen::Vector3d v = (spec.piPoints[i] - effectivePts.back()).normalized();
        const double thetaRad = std::acos(std::clamp(u.dot(v), -1.0, 1.0));
        if (thetaRad <= kAngleEps) {
            effectivePts.back() = spec.piPoints[i];
        } else {
            effectivePts.push_back(spec.piPoints[i]);
        }
    }

    const std::size_t numPoints = effectivePts.size();
    const std::size_t numLegs = numPoints - 1;
    std::vector<Eigen::Vector3d> legDirs(numLegs);
    std::vector<double> legLens(numLegs, 0.0);

    for (std::size_t j = 0; j < numLegs; ++j) {
        const Eigen::Vector3d delta = effectivePts[j + 1] - effectivePts[j];
        const double len = delta.norm();
        legLens[j] = len;
        legDirs[j] = delta / len;
    }

    if (numLegs == 1) {
        BendSegmentGeometry seg;
        seg.segmentIndex = 0;
        seg.isArc = false;
        seg.pStart = effectivePts[0];
        seg.pEnd = effectivePts[1];
        seg.dir = legDirs[0];
        seg.lengthMm = legLens[0];
        report.straightSegments.push_back(seg);
        report.totalDevelopedLengthMm = legLens[0];
        report.valid = true;
        report.message = QStringLiteral("Straight BentTube validated (0 bends).");
        return report;
    }

    if (spec.clrMm <= 0.5 * spec.outerDiameterMm) {
        return failInvalid(
            QStringLiteral("ERR_INVALID_GEOMETRY"),
            QStringLiteral("CLR (%1 mm) must exceed tube outer radius (%2 mm).")
                .arg(spec.clrMm, 0, 'f', 2)
                .arg(0.5 * spec.outerDiameterMm, 0, 'f', 2));
    }

    std::vector<double> setbacks(numPoints, 0.0);
    std::vector<double> thetaRads(numPoints, 0.0);
    std::vector<bool> isActiveBend(numPoints, false);

    bool maxAngleExceeded = false;
    int maxAngleCorner = -1;
    double offendingAngleDeg = 0.0;

    for (std::size_t i = 1; i + 1 < numPoints; ++i) {
        const Eigen::Vector3d& u = legDirs[i - 1];
        const Eigen::Vector3d& v = legDirs[i];
        const double cosTheta = std::clamp(u.dot(v), -1.0, 1.0);
        const double thetaRad = std::acos(cosTheta);
        const double thetaDeg = thetaRad * kRadToDeg;
        thetaRads[i] = thetaRad;

        if (thetaRad >= M_PI - 1e-4 || thetaDeg > spec.maxBendAngleDeg + 1e-6) {
            maxAngleExceeded = true;
            if (maxAngleCorner < 0) {
                maxAngleCorner = static_cast<int>(i);
                offendingAngleDeg = thetaDeg;
            }
            continue;
        }
        if (thetaRad > kAngleEps) {
            isActiveBend[i] = true;
            setbacks[i] = spec.clrMm * std::tan(0.5 * thetaRad);
        }
    }

    if (maxAngleExceeded) {
        return failInvalid(
            QStringLiteral("ERR_MAX_BEND_ANGLE_EXCEEDED"),
            QStringLiteral("Bend at vertex %1 has angle %2 deg exceeding max %3 deg.")
                .arg(maxAngleCorner)
                .arg(offendingAngleDeg, 0, 'f', 2)
                .arg(spec.maxBendAngleDeg, 0, 'f', 2));
    }

    std::vector<int> overlapSegments;
    report.straightSegments.reserve(numLegs);
    for (std::size_t j = 0; j < numLegs; ++j) {
        const double tStart = (j == 0) ? 0.0 : setbacks[j];
        const double tEnd = (j + 1 == numLegs) ? 0.0 : setbacks[j + 1];
        const double rawLen = legLens[j] - tStart - tEnd;

        BendSegmentGeometry seg;
        seg.segmentIndex = static_cast<int>(j);
        seg.isArc = false;
        seg.dir = legDirs[j];
        seg.pStart = effectivePts[j] + tStart * legDirs[j];
        seg.pEnd = effectivePts[j + 1] - tEnd * legDirs[j];
        seg.lengthMm = rawLen;

        if (rawLen < -kLenEps) {
            overlapSegments.push_back(static_cast<int>(j));
        } else if (rawLen < 0.0) {
            seg.lengthMm = 0.0;
            seg.pEnd = seg.pStart;
        }
        report.straightSegments.push_back(seg);
    }

    bool hasPrevNormal = false;
    Eigen::Vector3d prevNormal = Eigen::Vector3d::UnitZ();
    double pendingStraightMm = 0.0;
    double developedLen = 0.0;

    for (std::size_t j = 0; j < numLegs; ++j) {
        const double segLen = std::max(0.0, report.straightSegments[j].lengthMm);
        pendingStraightMm += segLen;
        developedLen += segLen;

        const std::size_t cornerIdx = j + 1;
        if (cornerIdx + 1 >= numPoints || !isActiveBend[cornerIdx]) continue;

        const Eigen::Vector3d& u = legDirs[cornerIdx - 1];
        const Eigen::Vector3d& v = legDirs[cornerIdx];
        const double thetaRad = thetaRads[cornerIdx];
        const double setback = setbacks[cornerIdx];
        const Eigen::Vector3d crossVec = u.cross(v);
        const double crossNorm = crossVec.norm();
        if (crossNorm <= 1e-9) continue;

        const Eigen::Vector3d arcNormal = crossVec / crossNorm;
        const Eigen::Vector3d inwardIn = arcNormal.cross(u).normalized();
        const Eigen::Vector3d pTanIn = effectivePts[cornerIdx] - setback * u;
        const Eigen::Vector3d pTanOut = effectivePts[cornerIdx] + setback * v;
        const Eigen::Vector3d arcCenter = pTanIn + spec.clrMm * inwardIn;
        const Eigen::Vector3d rMid =
            (-inwardIn) * std::cos(0.5 * thetaRad) + u * std::sin(0.5 * thetaRad);
        const Eigen::Vector3d pArcMid = arcCenter + spec.clrMm * rMid;
        const double rotationDeg = hasPrevNormal
            ? computeDihedralDeg(prevNormal, arcNormal, u) : 0.0;

        const int bendIndex = static_cast<int>(report.bendArcs.size());
        BendSegmentGeometry arc;
        arc.segmentIndex = bendIndex;
        arc.afterStraightIndex = static_cast<int>(j);
        arc.isArc = true;
        arc.pStart = pTanIn;
        arc.pEnd = pTanOut;
        arc.pTangentIn = pTanIn;
        arc.pTangentOut = pTanOut;
        arc.pArcMid = pArcMid;
        arc.arcCenter = arcCenter;
        arc.arcNormal = arcNormal;
        arc.radiusMm = spec.clrMm;
        arc.angleDeg = thetaRad * kRadToDeg;
        arc.setbackMm = setback;
        arc.rotationDeg = rotationDeg;
        arc.lengthMm = spec.clrMm * thetaRad;
        report.bendArcs.push_back(arc);

        YbcBendRecord ybc;
        ybc.bendIndex = bendIndex;
        ybc.feedY_mm = pendingStraightMm;
        ybc.rotateB_deg = rotationDeg;
        ybc.bendC_deg = arc.angleDeg;
        ybc.clr_mm = spec.clrMm;
        report.ybcTable.push_back(ybc);

        developedLen += arc.lengthMm;
        pendingStraightMm = 0.0;
        prevNormal = arcNormal;
        hasPrevNormal = true;
    }

    report.totalDevelopedLengthMm = developedLen;

    if (!overlapSegments.empty()) {
        report.valid = false;
        report.errorCode = QStringLiteral("ERR_BEND_OVERLAP");
        report.violatingSegmentIndices = overlapSegments;
        report.message = QStringLiteral("Bend tangent overlap on segment %1 (length %2 mm < 0).")
            .arg(overlapSegments.front())
            .arg(report.straightSegments[static_cast<std::size_t>(overlapSegments.front())].lengthMm, 0, 'f', 2);
        return report;
    }

    if (!report.bendArcs.empty() && spec.minClampLengthMm > kLenEps) {
        for (std::size_t j = 0; j < report.straightSegments.size(); ++j) {
            if (report.straightSegments[j].lengthMm < spec.minClampLengthMm - kLenEps) {
                report.straightSegments[j].isClampViolation = true;
                report.violatingSegmentIndices.push_back(static_cast<int>(j));
            }
        }
    }

    report.valid = true;
    if (!report.violatingSegmentIndices.empty()) {
        report.hasClampViolation = true;
        report.errorCode = QStringLiteral("ERR_MIN_CLAMP_VIOLATION");
        const int firstIdx = report.violatingSegmentIndices.front();
        report.message = QStringLiteral("Segment %1 length (%2 mm) is below min clamp length (%3 mm).")
            .arg(firstIdx)
            .arg(report.straightSegments[static_cast<std::size_t>(firstIdx)].lengthMm, 0, 'f', 2)
            .arg(spec.minClampLengthMm, 0, 'f', 2);
    } else {
        report.hasClampViolation = false;
        report.errorCode.clear();
        report.message = QStringLiteral("BentTube validated (%1 bends, L=%2 mm).")
            .arg(static_cast<int>(report.bendArcs.size()))
            .arg(report.totalDevelopedLengthMm, 0, 'f', 2);
    }
    return report;
}

} // namespace TubeCAD::TubeCore
