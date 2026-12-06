// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/SheetCutEtchNotchOps.h
// Layer 2 Normal Cut across Bends, Unfold/Fold/NoBends, Bend Notch (SW 2025/2026) & Native Laser Etch.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::SheetMetalCore {

struct NormalCutSpec {
    int targetBendId = -1; // >= 0: cut spans across this bend zone; -1: planar cut on hostFlangeId
    int hostFlangeId = 0;
    CutOpeningKind kind = CutOpeningKind::Polygon;
    // For bend-spanning cut: x = offset across bend from bend center, y = offset along bend line.
    // For planar flange cut: local 2D coordinates in hostFlangeId's localPlane.
    Vec2 center2D;
    double lengthMm = 30.0;
    double widthMm = 10.0;
    double circleRadiusMm = 5.0;
    double slotAngleRad = 0.0;
    bool linkToThickness = true;
    bool optimizeGeometry = true;
};

struct NormalCutResult {
    bool valid = false;
    QString errorCode;
    QString errorMessage;
    TopoDS_Shape foldedShape;
    double flatCutLengthMm = 0.0;
    double flatCutWidthMm = 0.0;
    double flatWallAngleDeg = 90.0;
    Poly2D flatCutLoopCW;
};

struct BendNotchSpec {
    std::vector<int> bendIds;
    bool collectAllBends = true;
    BendNotchShape shape = BendNotchShape::Triangular;
    double widthMm = 3.0;
    double depthMm = 2.0;
    double radiusMm = 1.5;
};

enum class LaserEtchSource {
    SketchPolylines = 0,
    PartIdText = 1,
    AutoWeldLocatorTicks = 2
};

struct LaserEtchSpec {
    int hostFlangeId = 0;
    LaserEtchSource source = LaserEtchSource::PartIdText;
    QString text;
    Vec2 originLocal2D;
    double textHeightMm = 6.0;
    std::vector<std::vector<Vec2>> sketchPolylinesLocal2D;
};

struct UnfoldFoldSpec {
    int fixedFlangeId = 0;
    std::vector<int> bendIds;
    bool collectAllBends = true;
};

struct CutEtchOpResult {
    bool valid = false;
    QString errorCode;
    QString errorMessage;
    TopoDS_Shape foldedShape;
    int addedNotchCount = 0;
    int addedEtchStrokeCount = 0;
    double volumeDeltaMm3 = 0.0;
};

class SheetCutEtchNotchOps {
public:
    static NormalCutResult applyNormalCut(SheetMetalPart& part,
                                          const NormalCutSpec& spec,
                                          int sourceOpId = 0);

    static CutEtchOpResult applyUnfold(SheetMetalPart& part,
                                       const UnfoldFoldSpec& spec,
                                       int sourceOpId = 0);

    static CutEtchOpResult applyFold(SheetMetalPart& part,
                                     const UnfoldFoldSpec& spec,
                                     int sourceOpId = 0);

    static bool setNoBends(SheetMetalPart& part, bool enableNoBends, QString* errorOut = nullptr);

    static CutEtchOpResult applyBendNotch(SheetMetalPart& part,
                                          const BendNotchSpec& spec,
                                          int sourceOpId = 0);

    static CutEtchOpResult applyLaserEtch(SheetMetalPart& part,
                                          const LaserEtchSpec& spec,
                                          int sourceOpId = 0);

    static std::vector<std::vector<Vec2>> generateStickFontPolylines(const QString& text,
                                                                     Vec2 origin,
                                                                     double heightMm);
};

} // namespace TubeCAD::SheetMetalCore
