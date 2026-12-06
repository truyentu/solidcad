// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/MiterFlangeBuilder.h
// Layer 2 Miter Flange Engine: Perpendicular Profile Swept Around Multi-Edge Chain with Auto-Miter.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/SheetMetalCore/BendMath.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::SheetMetalCore {

struct MiterFlangeSpec {
    int parentFlangeId = 0;
    std::vector<int> edgeIndices;
    // Open 2D polyline in cross-section perpendicular to edge:
    // (0,0) = start at parent outer edge; +y = fold direction (Up); -x = inward over plate, +x = outward.
    std::vector<Vec2> profilePolyline2D;
    FlangePosition flangePosition = FlangePosition::MaterialInside;
    double gapDistanceMm = 0.50;
    double startOffsetMm = 0.0;
    double endOffsetMm = 0.0;
    bool trimSideBends = true;
    BendDirection direction = BendDirection::Up;
    BendLocalOverride localOverride;
};

struct MiterFlangeResult {
    bool valid = false;
    QString errorCode;
    QString errorMessage;
    TopoDS_Shape foldedShape;
    std::vector<int> addedFlangeIds;
    std::vector<int> addedBendIds;
    double measuredMinMiterGapMm = 0.0;
    FlatBlankMetrics flatMetrics;
};

class MiterFlangeBuilder {
public:
    static MiterFlangeResult apply(SheetMetalPart& part,
                                   const MiterFlangeSpec& spec,
                                   int sourceOpId = 0);
};

} // namespace TubeCAD::SheetMetalCore
