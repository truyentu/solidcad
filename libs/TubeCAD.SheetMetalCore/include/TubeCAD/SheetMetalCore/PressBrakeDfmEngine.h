// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/PressBrakeDfmEngine.h
// Layer 2 4-Rule Live Press-Brake DFM Engine (Self-Intersection, Min Flange V-Die, Hole/Slot-to-Bend, Relief).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>

#include <QString>

#include <vector>

namespace TubeCAD::SheetMetalCore {

enum class DfmSeverity {
    Error = 0,
    Warning = 1
};

struct PressBrakeDfmViolation {
    DfmSeverity severity = DfmSeverity::Warning;
    QString code;
    int flangeId = -1;
    int bendId = -1;
    int openingId = -1;
    double actualValueMm = 0.0;   // Length / distance / depth in mm, or overlap area in mm^2
    double requiredValueMm = 0.0; // Threshold in mm, or 0.01 mm^2 for self-intersection
    Vec2 locationFlat2D;
    Geometry::Point3 location3D;
    QString message;
    QString suggestion;
};

struct PressBrakeDfmReport {
    bool allClear = true;
    bool hasBlockingError = false;
    int errorCount = 0;
    int warningCount = 0;
    std::vector<PressBrakeDfmViolation> violations;

    bool hasCode(const QString& code) const {
        for (const auto& v : violations) {
            if (v.code == code) return true;
        }
        return false;
    }
};

class PressBrakeDfmEngine {
public:
    static constexpr double kSelfIntersectionAreaThresholdMm2 = 0.01;

    static PressBrakeDfmReport analyze(
        const SheetMetalPart& part,
        const FlatPatternProjection2D* precomputedFlat = nullptr);
};

} // namespace TubeCAD::SheetMetalCore
