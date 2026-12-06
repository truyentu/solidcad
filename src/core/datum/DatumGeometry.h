/**
 * @file DatumGeometry.h
 * @brief Reference geometry types for CAD operations
 *
 * Provides datum planes, axes, and points for use as references
 * in CAD operations like mirroring, sketching, and transformations.
 */

#pragma once

#include <QString>
#include <vector>

#include <gp_Pln.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pnt.hxx>
#include <gp_Dir.hxx>

/**
 * @enum DatumType
 * @brief Types of reference geometry
 */
enum class DatumType {
    Plane,           // Mặt phẳng tham chiếu
    Axis,            // Trục tham chiếu
    Point,           // Điểm tham chiếu
    CoordinateSystem // Hệ tọa độ local
};

/**
 * @enum PlaneCreationMode
 * @brief How the plane was created (for persistence/editing)
 */
enum class PlaneCreationMode {
    Standard,        // XY, XZ, YZ planes
    ThreePoints,     // 3 điểm
    TwoPoints,       // Midplane giữa 2 điểm
    PointAndNormal,  // 1 điểm + normal direction
    OffsetFromPlane, // Offset từ plane khác
    LineAndPoint,    // Đường + điểm
    TwoAxes          // Plane chứa 2 axes giao nhau
};

/**
 * @enum StandardPlane
 * @brief Pre-defined standard planes
 */
enum class StandardPlane {
    XY,         // Z = 0 (Top view)
    XZ,         // Y = 0 (Front view)
    YZ,         // X = 0 (Right view)
    XY_Offset,  // Z = offset
    XZ_Offset,  // Y = offset
    YZ_Offset   // X = offset
};

/**
 * @brief Convert StandardPlane to string for display
 */
inline QString standardPlaneToString(StandardPlane plane) {
    switch (plane) {
        case StandardPlane::XY: return QStringLiteral("XY Plane");
        case StandardPlane::XZ: return QStringLiteral("XZ Plane");
        case StandardPlane::YZ: return QStringLiteral("YZ Plane");
        case StandardPlane::XY_Offset: return QStringLiteral("XY Offset");
        case StandardPlane::XZ_Offset: return QStringLiteral("XZ Offset");
        case StandardPlane::YZ_Offset: return QStringLiteral("YZ Offset");
    }
    return QStringLiteral("Unknown");
}

/**
 * @brief Convert PlaneCreationMode to string
 */
inline QString planeCreationModeToString(PlaneCreationMode mode) {
    switch (mode) {
        case PlaneCreationMode::Standard: return QStringLiteral("Standard");
        case PlaneCreationMode::ThreePoints: return QStringLiteral("3 Points");
        case PlaneCreationMode::TwoPoints: return QStringLiteral("Midplane");
        case PlaneCreationMode::PointAndNormal: return QStringLiteral("Point+Normal");
        case PlaneCreationMode::OffsetFromPlane: return QStringLiteral("Offset");
        case PlaneCreationMode::LineAndPoint: return QStringLiteral("Line+Point");
        case PlaneCreationMode::TwoAxes: return QStringLiteral("2 Axes");
    }
    return QStringLiteral("Unknown");
}

/**
 * @struct DatumPlane
 * @brief A reference plane with creation info
 */
struct DatumPlane {
    int id = 0;
    QString name;
    PlaneCreationMode creationMode = PlaneCreationMode::Standard;
    StandardPlane standardType = StandardPlane::XY;  // Only used if creationMode == Standard

    // Underlying OCCT geometry
    gp_Pln plane;

    // Creation parameters (for editing/persistence)
    std::vector<gp_Pnt> creationPoints;  // Points used to create
    int baseRefId = -1;                   // Reference plane ID for offset
    double offsetDistance = 0.0;          // Offset distance
    int axisRef1Id = -1;                  // First axis ID for TwoAxes mode
    int axisRef2Id = -1;                  // Second axis ID for TwoAxes mode

    // Display properties
    bool isVisible = true;
    bool isLocked = false;               // Prevent deletion of standard planes
    double displaySize = 200.0;          // mm - size of plane visualization
    double opacity = 0.15;               // 0-1 (lower = more transparent)

    // Color (RGB 0-1)
    double colorR = 0.5;
    double colorG = 0.5;
    double colorB = 0.8;

    // Helper to check if this is a standard plane
    bool isStandard() const {
        return creationMode == PlaneCreationMode::Standard;
    }
};

/**
 * @struct DatumAxis
 * @brief A reference axis (line through space)
 */
struct DatumAxis {
    int id = 0;
    QString name;

    // Underlying OCCT geometry
    gp_Ax1 axis;

    // Creation parameters
    gp_Pnt point1;
    gp_Pnt point2;

    // Display properties
    bool isVisible = true;
    bool isLocked = false;
    double displayLength = 300.0;  // mm - total length of axis visualization

    // Color (RGB 0-1)
    double colorR = 0.8;
    double colorG = 0.2;
    double colorB = 0.2;
};

/**
 * @struct DatumPoint
 * @brief A reference point
 */
struct DatumPoint {
    int id = 0;
    QString name;

    // Underlying OCCT geometry
    gp_Pnt point;

    // Display properties
    bool isVisible = true;
    double displayRadius = 5.0;  // mm

    // Color (RGB 0-1)
    double colorR = 0.2;
    double colorG = 0.8;
    double colorB = 0.2;
};

