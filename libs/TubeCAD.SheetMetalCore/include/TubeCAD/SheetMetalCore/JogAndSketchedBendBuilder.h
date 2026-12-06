// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/JogAndSketchedBendBuilder.h
// Layer 2 Jog (S-Bend + Fix Projected Length, R75) & Sketched Bend (4 Bend Positions, R76).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/SheetMetalCore/BendMath.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::SheetMetalCore {

enum class JogPosition {
    BendCenterline = 0,
    MaterialInside = 1,
    MaterialOutside = 2,
    BendOutside = 3
};

enum class SketchedBendPosition {
    BendCenterline = 0,
    MaterialInside = 1,
    MaterialOutside = 2,
    BendOutside = 3
};

struct JogSpec {
    int hostFlangeId = 0;
    Vec2 lineStartLocal2D;
    Vec2 lineEndLocal2D;
    Vec2 fixedSidePointLocal2D;
    double offsetDistanceMm = 12.0;
    JogOffsetDimension dimensionMode = JogOffsetDimension::OutsideOffset;
    JogPosition jogPosition = JogPosition::BendCenterline;
    bool fixProjectedLength = true;
    double jogAngleDeg = 90.0;
    BendDirection direction = BendDirection::Up;
    BendLocalOverride localOverride;
};

struct SketchedBendLine {
    Vec2 startLocal2D;
    Vec2 endLocal2D;
    double bendAngleDeg = 45.0;
    SketchedBendPosition position = SketchedBendPosition::BendCenterline;
    BendDirection direction = BendDirection::Up;
};

struct SketchedBendSpec {
    int hostFlangeId = 0;
    Vec2 fixedSidePointLocal2D;
    std::vector<SketchedBendLine> bendLines;
    BendLocalOverride localOverride;
};

struct JogOrSketchedBendResult {
    bool valid = false;
    QString errorCode;
    QString errorMessage;
    TopoDS_Shape foldedShape;
    std::vector<int> addedFlangeIds;
    std::vector<int> addedBendIds;
    double projectedSpanMm = 0.0;
    double fixedFaceMaxDriftMm = 0.0;
    FlatBlankMetrics flatMetrics;
};

class JogAndSketchedBendBuilder {
public:
    static JogOrSketchedBendResult applyJog(SheetMetalPart& part,
                                            const JogSpec& spec,
                                            int sourceOpId = 0);

    static JogOrSketchedBendResult applySketchedBend(SheetMetalPart& part,
                                                     const SketchedBendSpec& spec,
                                                     int sourceOpId = 0);
};

} // namespace TubeCAD::SheetMetalCore
