// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/SheetMetalGeometryTypes.h
// Layer 2 geometric primitives, flange tree nodes, cuts, etch strokes & flat pattern projection.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/SheetMetalCore/BendMath.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::SheetMetalCore {

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

using Poly2D = std::vector<Vec2>;

enum class CutOpeningKind {
    Circle = 0,
    Slot = 1,
    Polygon = 2
};

struct CutOpening2D {
    int id = 0;
    int sourceOpId = 0;
    CutOpeningKind kind = CutOpeningKind::Polygon;
    Vec2 center;
    double radiusMm = 0.0;
    double lengthMm = 0.0;
    double widthMm = 0.0;
    double angleRad = 0.0;
    Poly2D contourCW;
    bool spansBend = false;
    int spannedBendId = -1;
    int hostFlangeId = 0;
    bool isNormalCut = true;
};

struct EtchPolyline2D {
    int id = 0;
    int sourceOpId = 0;
    int hostFlangeId = 0;
    QString label;
    std::vector<Vec2> pointsLocal2D;
    std::vector<Geometry::Point3> points3D;
};

enum class BendNotchShape {
    Triangular = 0,
    Circular = 1,
    Rectangular = 2
};

struct BendNotchRecord {
    int sourceOpId = 0;
    int bendId = -1; // -1 = all bends
    BendNotchShape shape = BendNotchShape::Triangular;
    double widthMm = 3.0;
    double depthMm = 2.0;
    double radiusMm = 1.5;
    bool applyToFlatOnly = true;
};

enum class CornerReliefKind {
    Rectangular = 0,
    Circular = 1,
    Tear = 2,
    Obround = 3,
    ConstantWidth = 4,
    BendBulgeRelief = 5
};

struct CornerReliefRecord {
    int sourceOpId = 0;
    int flangeId = -1;
    int bendId = -1;
    CornerReliefKind kind = CornerReliefKind::Circular;
    Vec2 centerLocal2D;
    double diameterOrWidthMm = 4.0;
    double depthMm = 4.0;
    bool isThreeBend = false;
};

struct WeldedCornerRecord {
    int sourceOpId = 0;
    int flangeAId = -1;
    int flangeBId = -1;
    double weldRadiusMm = 2.0;
    bool stopAtBend = true;
    bool excludeFromFlatPattern = true;
    TopoDS_Shape weldBeadShape;
};

struct TabProtrusion2D {
    int sourceOpId = 0;
    int hostFlangeId = 0;
    int edgeIndex = -1;
    Vec2 edgeStartLocal2D;
    Vec2 edgeEndLocal2D;
    Vec2 outwardDirLocal2D;
    double tabLengthMm = 15.0;
    double tabHeightMm = 3.0;
    double centerAlongEdgeMm = 0.0;
    Poly2D tabPolyLocal2D;
};

struct FlangeFaceNode {
    int id = 0;
    int parentId = -1;
    int parentBendId = -1;
    int sourceOpId = 0;
    Geometry::Plane localPlane;
    Poly2D outerPolygon2D; // CCW in flange local 2D frame
    std::vector<CutOpening2D> openings2D;
    std::vector<TabProtrusion2D> tabs2D;

    // Attachment edge in parent flange's local 2D frame
    Vec2 attachStartParent2D;
    Vec2 attachEndParent2D;
    Vec2 attachOutwardParent2D = {1.0, 0.0};
    double parentSetbackMm = 0.0;
    double childSetbackMm = 0.0;
    double ovsFlangeLengthMm = 0.0;
    double bendWidthMm = 0.0;

    bool isHemReturn = false;
    bool isRolledArcOnly = false;
    bool requiresRelief = false;
    bool hasReliefCut = false;
    double reliefDepthMm = 0.0;
    double reliefWidthMm = 0.0;
    AutoReliefShape reliefShape = AutoReliefShape::Obround;
    bool reliefAtStart = false;
    bool reliefAtEnd = false;
    double attachStartOffsetMm = 0.0;
    double attachEndOffsetMm = 0.0;
    std::vector<double> stlProfileHeightsMm; // Non-empty for Up-to-STL trimmed top edge
};

struct FlatBendLine2D {
    int bendId = 0;
    int sequenceOrder = 1;
    bool isBendUp = true;
    bool isRip = false;
    double angleDeg = 90.0;
    double insideRadiusMm = 2.0;
    double kFactor = 0.42;
    double bendAllowanceMm = 0.0;
    double bendDeductionMm = 0.0;
    Vec2 p0;
    Vec2 p1;
    Vec2 normalDir; // Points from parent toward child in flat 2D frame
    double halfStripWidthMm = 0.0;
};

struct FlatFlangePatch2D {
    int flangeId = 0;
    int parentFlangeId = -1;
    int parentBendId = -1;
    Poly2D polygonCCW;
};

struct FlatPatternProjection2D {
    bool valid = false;
    QString errorCode;
    QString errorMessage;
    double computeTimeMs = 0.0;

    Poly2D outerBoundaryCCW;
    std::vector<Poly2D> innerCutLoopsCW;
    std::vector<CutOpening2D> flatOpenings;
    std::vector<FlatBendLine2D> bendLines;
    std::vector<std::vector<Vec2>> etchPolylines;
    std::vector<FlatFlangePatch2D> flangePatches;

    double minX = 0.0;
    double minY = 0.0;
    double maxX = 0.0;
    double maxY = 0.0;
    double blankLengthMm = 0.0;
    double blankWidthMm = 0.0;
    double grainDirectionDeg = 0.0;
    int bendNotchCount = 0;
};

} // namespace TubeCAD::SheetMetalCore
