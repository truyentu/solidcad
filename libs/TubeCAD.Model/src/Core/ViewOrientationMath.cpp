// libs/TubeCAD.Model/src/Core/ViewOrientationMath.cpp
#include <TubeCAD/Model/Core/ViewOrientationMath.h>

#include <QStringList>
#include <algorithm>
#include <cmath>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;

Geometry::Vector3 safeOrthonormalUp(const Geometry::Vector3& unitEye)
{
    Geometry::Vector3 refUp = Geometry::Vector3::unitY();
    if (std::abs(unitEye.dot(refUp)) > 0.98) {
        refUp = (unitEye.y() > 0.0) ? Geometry::Vector3(0.0, 0.0, -1.0)
                                    : Geometry::Vector3(0.0, 0.0, 1.0);
    }
    const Geometry::Vector3 right = refUp.cross(unitEye).normalized();
    return unitEye.cross(right).normalized();
}

void cornerWeights(AxonometricMode mode, double& wx, double& wy, double& wz)
{
    switch (mode) {
    case AxonometricMode::Dimetric:
        wx = 1.0; wy = 0.68; wz = 1.0;
        break;
    case AxonometricMode::Trimetric:
        wx = 1.22; wy = 0.72; wz = 0.92;
        break;
    case AxonometricMode::Isometric:
    default:
        wx = 1.0; wy = 1.0; wz = 1.0;
        break;
    }
}

} // namespace

std::vector<StandardViewSpec> ViewOrientationMath::build26StandardViews(AxonometricMode cornerMode)
{
    std::vector<StandardViewSpec> out;
    out.reserve(26);

    // 1. Six Principal Faces
    out.push_back({QStringLiteral("front"),  QStringLiteral("Front"),  {0, 0, 1},  {0, 1, 0},  true, false, false});
    out.push_back({QStringLiteral("back"),   QStringLiteral("Back"),   {0, 0, -1}, {0, 1, 0},  true, false, false});
    out.push_back({QStringLiteral("left"),   QStringLiteral("Left"),   {-1, 0, 0}, {0, 1, 0},  true, false, false});
    out.push_back({QStringLiteral("right"),  QStringLiteral("Right"),  {1, 0, 0},  {0, 1, 0},  true, false, false});
    out.push_back({QStringLiteral("top"),    QStringLiteral("Top"),    {0, 1, 0},  {0, 0, -1}, true, false, false});
    out.push_back({QStringLiteral("bottom"), QStringLiteral("Bottom"), {0, -1, 0}, {0, 0, 1},  true, false, false});

    // 2. Twelve 45-degree Edge Bevels
    for (int sx = -1; sx <= 1; ++sx) {
        for (int sy = -1; sy <= 1; ++sy) {
            for (int sz = -1; sz <= 1; ++sz) {
                const int nonZero = (sx != 0 ? 1 : 0) + (sy != 0 ? 1 : 0) + (sz != 0 ? 1 : 0);
                if (nonZero != 2) continue;
                const Geometry::Vector3 eye = Geometry::Vector3(sx, sy, sz).normalized();
                const QString id = QStringLiteral("edge_%1_%2_%3").arg(sx).arg(sy).arg(sz);
                QStringList parts;
                if (sy > 0) parts << QStringLiteral("Top");
                if (sy < 0) parts << QStringLiteral("Bottom");
                if (sz > 0) parts << QStringLiteral("Front");
                if (sz < 0) parts << QStringLiteral("Back");
                if (sx > 0) parts << QStringLiteral("Right");
                if (sx < 0) parts << QStringLiteral("Left");
                out.push_back({id, parts.join(QLatin1Char('-')), eye, safeOrthonormalUp(eye), false, true, false});
            }
        }
    }

    // 3. Eight Axonometric Corners
    double wx = 1.0, wy = 1.0, wz = 1.0;
    cornerWeights(cornerMode, wx, wy, wz);
    for (int sx : {1, -1}) {
        for (int sy : {1, -1}) {
            for (int sz : {1, -1}) {
                const Geometry::Vector3 eye = Geometry::Vector3(sx * wx, sy * wy, sz * wz).normalized();
                const bool isPrimaryIso = (sx == 1 && sy == 1 && sz == 1);
                const QString id = isPrimaryIso
                    ? QStringLiteral("iso")
                    : QStringLiteral("corner_%1_%2_%3").arg(sx).arg(sy).arg(sz);
                const QString label = isPrimaryIso
                    ? QStringLiteral("Isometric")
                    : QStringLiteral("Iso (%1%2%3)")
                          .arg(sx > 0 ? "+" : "-")
                          .arg(sy > 0 ? "+" : "-")
                          .arg(sz > 0 ? "+" : "-");
                out.push_back({id, label, eye, safeOrthonormalUp(eye), false, false, true});
            }
        }
    }
    return out;
}

StandardViewSpec ViewOrientationMath::findStandardView(const QString& viewId, AxonometricMode cornerMode)
{
    const auto all = build26StandardViews(cornerMode);
    for (const auto& v : all) {
        if (v.id.compare(viewId, Qt::CaseInsensitive) == 0) return v;
    }
    return all.front();
}

CameraPose3D ViewOrientationMath::computeNormalToPose(
    const QString& targetKey,
    const Geometry::Plane& plane,
    double cameraDistance,
    const Geometry::Vector3& currentEyeDir,
    NormalFlipState& inOutState)
{
    const double dist = (std::isfinite(cameraDistance) && cameraDistance > 1.0) ? cameraDistance : 250.0;
    const Geometry::Vector3 n = plane.normal().normalized();
    Geometry::Vector3 x = plane.xAxis();
    x = (x - n * x.dot(n));
    if (x.length() < 1e-6) {
        x = (std::abs(n.x()) < 0.9) ? Geometry::Vector3::unitX() : Geometry::Vector3::unitY();
        x = (x - n * x.dot(n));
    }
    x = x.normalized();
    // Right-handed local Y = N x X stays upright on both +N frontside and -N backside!
    const Geometry::Vector3 localY = n.cross(x).normalized();

    const Geometry::Vector3 curEye = (currentEyeDir.length() > 1e-6)
        ? currentEyeDir.normalized()
        : Geometry::Vector3::unitZ();
    const Geometry::Vector3 prevEye = (inOutState.lastEyeDir.length() > 1e-6)
        ? inOutState.lastEyeDir.normalized()
        : n;

    const double cos5Deg = std::cos(5.0 * kPi / 180.0);
    const bool sameTarget = !targetKey.isEmpty() && (targetKey == inOutState.lastTargetKey);
    const bool alignedWithLast = (curEye.dot(prevEye) >= cos5Deg);

    if (sameTarget && alignedWithLast) {
        inOutState.flipSign = (inOutState.flipSign >= 0) ? -1 : 1;
    } else {
        // Also flip immediately if user was already looking right down +N on first click
        if (curEye.dot(n) >= cos5Deg) {
            inOutState.flipSign = -1;
        } else {
            inOutState.flipSign = 1;
        }
        inOutState.lastTargetKey = targetKey;
    }

    const Geometry::Vector3 chosenEye = n * static_cast<double>(inOutState.flipSign);
    inOutState.lastEyeDir = chosenEye;

    CameraPose3D pose;
    pose.focalPoint = plane.origin();
    pose.position = plane.origin() + chosenEye * dist;
    pose.viewUp = localY;
    pose.flipSign = inOutState.flipSign;
    return pose;
}

Geometry::Plane ViewOrientationMath::nearestGlobalCoordinatePlane(
    const Geometry::Vector3& currentEyeDir,
    const Geometry::Point3& center)
{
    const Geometry::Vector3 e = (currentEyeDir.length() > 1e-6)
        ? currentEyeDir.normalized()
        : Geometry::Vector3::unitZ();
    const double ax = std::abs(e.x());
    const double ay = std::abs(e.y());
    const double az = std::abs(e.z());

    if (az >= ax && az >= ay) {
        const double s = (e.z() >= 0.0) ? 1.0 : -1.0;
        return Geometry::Plane(center, Geometry::Vector3(0, 0, s), Geometry::Vector3(s, 0, 0));
    }
    if (ax >= ay) {
        const double s = (e.x() >= 0.0) ? 1.0 : -1.0;
        return Geometry::Plane(center, Geometry::Vector3(s, 0, 0), Geometry::Vector3(0, 0, -s));
    }
    const double s = (e.y() >= 0.0) ? 1.0 : -1.0;
    return Geometry::Plane(center, Geometry::Vector3(0, s, 0), Geometry::Vector3(1, 0, 0));
}

Geometry::Vector3 ViewOrientationMath::rollViewUp90Deg(
    const Geometry::Vector3& eyeDir,
    const Geometry::Vector3& currentUp,
    bool clockwise)
{
    const Geometry::Vector3 e = (eyeDir.length() > 1e-6) ? eyeDir.normalized() : Geometry::Vector3::unitZ();
    Geometry::Vector3 u = currentUp - e * currentUp.dot(e);
    if (u.length() < 1e-6) u = safeOrthonormalUp(e);
    else u = u.normalized();
    // Rodrigues 90-deg rotation around eyeDir
    const Geometry::Vector3 crossVec = e.cross(u).normalized();
    return clockwise ? crossVec : (crossVec * -1.0);
}

int ViewOrientationMath::classifyMouseGestureSector8Way(
    double dxScreenPx, double dyScreenPx, double innerCancelRadiusPx) noexcept
{
    if (!std::isfinite(dxScreenPx) || !std::isfinite(dyScreenPx)) return -1;
    const double r = std::hypot(dxScreenPx, dyScreenPx);
    if (r < std::max(1.0, innerCancelRadiusPx)) return -1;
    // Angle clockwise from North (0, -1): atan2(dx, -dy) in (-pi, pi]
    double deg = std::atan2(dxScreenPx, -dyScreenPx) * 180.0 / kPi;
    if (deg < 0.0) deg += 360.0;
    return static_cast<int>(std::floor((deg + 22.5) / 45.0)) % 8;
}

double ViewOrientationMath::snapInstant3DRulerValue(
    double rawValueMm, bool fineShiftMode, double minValMm) noexcept
{
    if (!std::isfinite(rawValueMm)) return minValMm;
    const double step = fineShiftMode ? 0.5 : 5.0;
    const double snapped = std::round(rawValueMm / step) * step;
    return std::max(minValMm, snapped);
}

} // namespace TubeCAD::Model
