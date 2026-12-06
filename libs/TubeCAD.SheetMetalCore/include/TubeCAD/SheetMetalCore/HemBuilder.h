// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/HemBuilder.h
// Layer 2 Sheet Metal Hem Builder: Closed, Open, Tear Drop, Rolled (R74).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/SheetMetalCore/BendMath.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>

#include <QString>
#include <QStringList>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::SheetMetalCore {

enum class HemType {
    Closed = 0,
    Open = 1,
    TearDrop = 2,
    Rolled = 3
};

struct HemSpec {
    int parentFlangeId = 0;
    std::vector<int> edgeIndices;
    HemType type = HemType::Open;
    HemPosition position = HemPosition::MaterialInside;
    BendDirection direction = BendDirection::Up;
    double lengthMm = 10.0;
    double gapMm = 1.50;
    double angleDeg = 210.0;
    double radiusMm = 1.50;
    double startOffsetMm = 0.0;
    double endOffsetMm = 0.0;
    double miterGapMm = 0.50;
};

struct HemResult {
    bool valid = false;
    QString errorCode;
    QString errorMessage;
    QStringList warnings;
    TopoDS_Shape foldedShape;
    std::vector<int> addedFlangeIds;
    std::vector<int> addedBendIds;
    FlatBlankMetrics flatMetrics;
};

class HemBuilder {
public:
    static HemResult apply(SheetMetalPart& part,
                           const HemSpec& spec,
                           int sourceOpId = 0);
};

} // namespace TubeCAD::SheetMetalCore
