// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/SheetCornerReliefOps.h
// Layer 2 Closed Corner (30..150 deg UP-03), Welded Corner, Break-Corner/Trim & Corner/Bulge Relief.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::SheetMetalCore {

enum class ClosedCornerMode {
    Butt = 0,
    Overlap = 1,
    Underlap = 2
};

struct ClosedCornerSpec {
    int flangeAId = -1;
    int flangeBId = -1;
    ClosedCornerMode mode = ClosedCornerMode::Butt;
    double gapDistanceMm = 0.50;
    double overlapRatio = 1.0;
    bool openBendRegion = false;
};

struct WeldedCornerSpec {
    int flangeAId = -1;
    int flangeBId = -1;
    double weldRadiusMm = 2.0;
    bool stopAtBend = true;
    bool addWeldSymbol = true;
};

enum class BreakCornerMode {
    Chamfer = 0,
    Fillet = 1
};

struct BreakCornerSpec {
    int flangeId = -1;
    std::vector<int> vertexIndices; // Empty = all free outer corners of flange
    BreakCornerMode mode = BreakCornerMode::Chamfer;
    double distanceOrRadiusMm = 5.0;
};

enum class CornerTrimShape {
    Circular = 0,
    Square = 1,
    BendWaist = 2
};

struct CornerTrimSpec {
    int flangeId = -1;
    CornerTrimShape shape = CornerTrimShape::Circular;
    double reliefRatio = 0.5;
};

struct CornerReliefSpec {
    int flangeAId = -1;
    int flangeBId = -1;
    CornerReliefKind kind = CornerReliefKind::Circular;
    double diameterOrWidthMm = 4.5;
    double depthMm = 4.5;
    bool isThreeBend = false;
    bool collectAllCorners = false;
};

struct CornerOpResult {
    bool valid = false;
    QString errorCode;
    QString errorMessage;
    TopoDS_Shape foldedShape;
    double measuredGapMm = 0.0;
    double cornerAngleDeg = 0.0;
    double wallPerpendicularityDeg = 90.0;
    int modifiedCornerCount = 0;
};

class SheetCornerReliefOps {
public:
    static CornerOpResult applyClosedCorner(SheetMetalPart& part,
                                            const ClosedCornerSpec& spec,
                                            int sourceOpId = 0);

    static CornerOpResult applyWeldedCorner(SheetMetalPart& part,
                                            const WeldedCornerSpec& spec,
                                            int sourceOpId = 0);

    static CornerOpResult applyBreakCorner(SheetMetalPart& part,
                                           const BreakCornerSpec& spec,
                                           int sourceOpId = 0);

    static CornerOpResult applyCornerTrim(SheetMetalPart& part,
                                          const CornerTrimSpec& spec,
                                          int sourceOpId = 0);

    static CornerOpResult applyCornerRelief(SheetMetalPart& part,
                                            const CornerReliefSpec& spec,
                                            int sourceOpId = 0);
};

} // namespace TubeCAD::SheetMetalCore
