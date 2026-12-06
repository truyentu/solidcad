// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/DimensionInfo.h
#pragma once

#include <QString>

namespace TubeCAD::Model {

/**
 * @brief Type of dimensional constraint
 */
enum class DimensionType {
    Length,             // Aligned line length
    Distance,           // Point-to-point, point-to-line, parallel line-line, or rim distance
    Radius,             // Circle or arc radius
    Diameter,           // Circle diameter (Ø)
    Angle,              // Angle between two lines (°)
    HorizontalDistance, // Signed ΔX along sketch plane U axis
    VerticalDistance,   // Signed ΔY along sketch plane V axis
    Diametral           // Centerline + point/line Ø 2x Revolve diameter
};

/**
 * @brief Dimension information for visualization and editing
 *
 * Links a visual dimension display to its solver constraint.
 * Stores position for text rendering, sign/orientation metadata, and selection state.
 */
struct DimensionInfo {
    int id = -1;                    // Unique dimension ID
    int constraintId = -1;          // Solver constraint ID (-1 when driven/reference)
    DimensionType type = DimensionType::Distance;

    int entity1Id = -1;             // Primary entity (line, circle, arc, point)
    int entity2Id = -1;             // Secondary entity (-1 if not used)

    double value = 0.0;             // Current displayed dimension value (positive mm or deg)

    // Display position (sketch 2D coordinates)
    double displayX = 0.0;
    double displayY = 0.0;
    double offsetDistance = 20.0;   // Offset from entity for text placement

    bool isSelected = false;
    bool isDriven = false;          // Driven (reference) dimension vs driving

    // Stage B-1 Smart Dimension metadata (backward-compatible defaults)
    double constraintSign = 1.0;    // +1 / -1 for signed PT_LINE_DISTANCE & PROJ_PT_DISTANCE
    bool angleSupplementary = false;// true => SLVS_C_ANGLE other=1 (supplementary quadrant)
    int anchorMode1 = 0;            // 0=Center/Default, 1=Min, 2=Max (Shift Circle/Arc rim)
    int anchorMode2 = 0;
    QString expression;             // Last entered math expression (e.g. "120/2")

    /**
     * @brief Get display text for dimension
     */
    QString displayText() const {
        QString base;
        switch (type) {
            case DimensionType::Radius:
                base = QStringLiteral("R%1").arg(value, 0, 'f', 2);
                break;
            case DimensionType::Diameter:
            case DimensionType::Diametral:
                base = QString(QChar(0x00D8)) + QString::number(value, 'f', 2); // Ø
                break;
            case DimensionType::Angle:
                base = QString::number(value, 'f', 1) + QChar(0x00B0); // °
                break;
            default:
                base = QString::number(value, 'f', 2);
                break;
        }
        return isDriven ? QStringLiteral("(%1)").arg(base) : base;
    }
};

} // namespace TubeCAD::Model
