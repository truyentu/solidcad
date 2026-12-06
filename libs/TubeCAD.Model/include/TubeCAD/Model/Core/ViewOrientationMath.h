// libs/TubeCAD.Model/include/TubeCAD/Model/Core/ViewOrientationMath.h
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>

#include <QString>
#include <vector>

namespace TubeCAD::Model {

enum class AxonometricMode {
    Isometric = 0,
    Dimetric = 1,
    Trimetric = 2
};

struct StandardViewSpec {
    QString id;
    QString label;
    Geometry::Vector3 eyeDirection; // Unit vector from focal point toward camera
    Geometry::Vector3 viewUp;       // Orthonormal screen-up unit vector
    bool isPrincipalFace = false;
    bool isEdgeBevel = false;
    bool isCorner = false;
};

struct CameraPose3D {
    Geometry::Point3 position = Geometry::Point3(0.0, 0.0, 100.0);
    Geometry::Point3 focalPoint = Geometry::Point3::origin();
    Geometry::Vector3 viewUp = Geometry::Vector3::unitY();
    int flipSign = 1; // +1 = +Normal frontside, -1 = -Normal 180-deg backside
};

struct NormalFlipState {
    QString lastTargetKey;
    int flipSign = 1;
    Geometry::Vector3 lastEyeDir = Geometry::Vector3::unitZ();
};

class ViewOrientationMath {
public:
    // Full 26-view catalog (6 principal faces + 12 45-deg edge bevels + 8 corners)
    static std::vector<StandardViewSpec> build26StandardViews(
        AxonometricMode cornerMode = AxonometricMode::Isometric);

    static StandardViewSpec findStandardView(
        const QString& viewId,
        AxonometricMode cornerMode = AxonometricMode::Isometric);

    // INS-SW-01 F03: 1st press aligns +Normal (horizontal = +XAxis);
    // consecutive 2nd press on same target within 5 deg flips 180 deg to -Normal
    // while flipping horizontal to -XAxis so ViewUp stays upright!
    static CameraPose3D computeNormalToPose(
        const QString& targetKey,
        const Geometry::Plane& plane,
        double cameraDistance,
        const Geometry::Vector3& currentEyeDir,
        NormalFlipState& inOutState);

    // Fallback when nothing is selected: snap to nearest global XY/XZ/YZ plane (+/-)
    static Geometry::Plane nearestGlobalCoordinatePlane(
        const Geometry::Vector3& currentEyeDir,
        const Geometry::Point3& center = Geometry::Point3::origin());

    // Screen-plane 90-degree roll around current viewing axis (+90 CCW or -90 CW)
    static Geometry::Vector3 rollViewUp90Deg(
        const Geometry::Vector3& eyeDir,
        const Geometry::Vector3& currentUp,
        bool clockwise);

    // INS-SW-05 F02: 8-Way Mouse Gesture sector classifier (0=N, 1=NE, 2=E, 3=SE, 4=S, 5=SW, 6=W, 7=NW; -1 if inside cancel radius)
    // Screen coordinates: +dx right, +dy down (Qt screen convention).
    static int classifyMouseGestureSector8Way(double dxScreenPx, double dyScreenPx, double innerCancelRadiusPx = 44.0) noexcept;

    // INS-SW-05 F03: Instant3D live ruler snapping (default 5.0 mm increment; fineMode Shift = 0.5 mm)
    static double snapInstant3DRulerValue(double rawValueMm, bool fineShiftMode = false, double minValMm = 0.5) noexcept;
};

} // namespace TubeCAD::Model
