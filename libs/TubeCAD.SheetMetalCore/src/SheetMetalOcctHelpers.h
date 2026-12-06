// libs/TubeCAD.SheetMetalCore/src/SheetMetalOcctHelpers.h
// Internal Layer-2 2D polygon math & OCCT 7.9.0 B-Rep helpers for TubeCAD.SheetMetalCore.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/SheetMetalCore/SheetMetalGeometryTypes.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>

#include <QString>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::SheetMetalCore::detail {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kRadToDeg = 180.0 / kPi;

// 2D vector & polygon utilities
inline Vec2 vAdd(Vec2 a, Vec2 b) noexcept { return {a.x + b.x, a.y + b.y}; }
inline Vec2 vSub(Vec2 a, Vec2 b) noexcept { return {a.x - b.x, a.y - b.y}; }
inline Vec2 vMul(double s, Vec2 a) noexcept { return {s * a.x, s * a.y}; }
inline double vDot(Vec2 a, Vec2 b) noexcept { return a.x * b.x + a.y * b.y; }
inline double vCross(Vec2 a, Vec2 b) noexcept { return a.x * b.y - a.y * b.x; }
double vLen(Vec2 a) noexcept;
Vec2 vNorm(Vec2 a) noexcept;

double signedArea2D(const Poly2D& poly) noexcept;
Poly2D ensureCCW(Poly2D poly);
Poly2D ensureCW(Poly2D poly);
bool pointInPolygon2D(Vec2 p, const Poly2D& poly) noexcept;
double pointToSegmentDist2D(Vec2 p, Vec2 a, Vec2 b) noexcept;
double polygonToPolygonMinDist2D(const Poly2D& a, const Poly2D& b) noexcept;
double convexOrGeneralPolyIntersectArea2D(const Poly2D& a, const Poly2D& b, Vec2* outCentroid = nullptr);
Poly2D clipPolygonHalfPlane(const Poly2D& poly, Vec2 planePt, Vec2 keepNormal);
Poly2D makeCirclePolyCW(Vec2 center, double radiusMm, int segments = 32);
Poly2D makeSlotPolyCW(Vec2 center, double lengthMm, double widthMm, double angleRad, int arcSegs = 12);

// Solves perpendicular cut-back distances (trimA, trimB) on two corner flanges at interior angle alphaRad
// so that exact 2D (and 3D) distance between the two flange walls equals gapMm for alpha in [30, 150] deg.
// mode: 0 = Butt (symmetric), 1 = Overlap (A extends over B by ratio*T), 2 = Underlap (B extends over A).
bool solveCornerTrimForGap(double alphaRad,
                           double thicknessMm,
                           double gapMm,
                           int mode,
                           double overlapRatio,
                           double& outTrimFromOuterCornerA,
                           double& outTrimFromOuterCornerB);

// Geometry::Plane utilities
Geometry::Plane makeFoldedChildPlane(const Geometry::Plane& parentPlane,
                                     Vec2 tangentStartParent2D,
                                     Vec2 tangentEndParent2D,
                                     Vec2 outwardParent2D,
                                     double thicknessMm,
                                     double insideRadiusMm,
                                     double bendAngleDeg,
                                     BendDirection dir,
                                     double foldFactor = 1.0);

// OCCT B-Rep solid builders
TopoDS_Face makePlanarFace2D(const Geometry::Plane& plane,
                             const Poly2D& outerCCW,
                             const std::vector<Poly2D>& holesCW = {});

TopoDS_Shape extrudePlanarPolygon(const Geometry::Plane& plane,
                                  const Poly2D& outerCCW,
                                  const std::vector<Poly2D>& holesCW,
                                  double depthPosMm,
                                  double depthNegMm);

TopoDS_Shape buildCylindricalBendSolid(const Geometry::Plane& parentPlane,
                                       Vec2 tangentStartParent2D,
                                       Vec2 tangentEndParent2D,
                                       Vec2 outwardParent2D,
                                       double thicknessMm,
                                       double insideRadiusMm,
                                       double bendAngleDeg,
                                       BendDirection dir,
                                       double overlapParentMm = 0.001,
                                       double overlapChildMm = 0.001);

TopoDS_Shape buildCoaxialBendCutSolid(const Geometry::Plane& parentPlane,
                                      Vec2 tangentStartParent2D,
                                      Vec2 tangentEndParent2D,
                                      Vec2 outwardParent2D,
                                      double thicknessMm,
                                      double insideRadiusMm,
                                      double bendAngleDeg,
                                      BendDirection dir,
                                      double radialMarginMm = 1.0);

Poly2D buildCornerReliefCutPoly2D(const CornerReliefRecord& rec);

void propagateChildFlangePlanesBFS(SheetMetalPart& part, int startFlangeId = 0);

void shiftParentEdgeForSetbackDelta(FlangeFaceNode& parent,
                                    const FlangeFaceNode& child,
                                    double oldParentSetbackMm,
                                    double deltaSetbackMm);

TopoDS_Shape buildExtrudedProfile2D(const Geometry::Plane& profilePlane,
                                    const std::vector<Vec2>& outerPts,
                                    const std::vector<bool>& outerIsArcMid,
                                    double extrudeStartMm,
                                    double extrudeEndMm);

TopoDS_Shape fuseSolidsSafe(const TopoDS_Shape& a, const TopoDS_Shape& b, double fuzzyMm = 1e-4);
TopoDS_Shape cutSolidsSafe(const TopoDS_Shape& target, const TopoDS_Shape& tool, double fuzzyMm = 1e-4);
bool validateOrFixSolid(TopoDS_Shape& shape);
double measureMinDistance3D(const TopoDS_Shape& a, const TopoDS_Shape& b);
double computeSolidVolumeMm3(const TopoDS_Shape& shape);

// Computes edge unit outward normal for edge index i of a CCW polygon
bool getPolygonEdgeFrame(const Poly2D& polyCCW,
                         int edgeIndex,
                         Vec2& outP0,
                         Vec2& outP1,
                         Vec2& outTangent,
                         Vec2& outOutward,
                         double& outLength);

// Recesses a single edge of a CCW polygon for full or partial bend setback + optional relief slots
Poly2D applyEdgeSetbackAndRelief(const Poly2D& polyCCW,
                                 int edgeIndex,
                                 double startInsetMm,
                                 double endInsetMm,
                                 double setbackMm,
                                 bool addStartRelief,
                                 bool addEndRelief,
                                 double reliefWidthMm,
                                 double reliefDepthMm);

// Rebuilds watertight OCCT 3D solid from a SheetMetalPart's flangeTree + bendTree
TopoDS_Shape rebuildPartBRepFromFlanges(const SheetMetalPart& part,
                                        std::vector<std::pair<int, TopoDS_Shape>>* outFlangeSolids = nullptr);

FlatBlankMetrics computeFlatMetricsQuick(const SheetMetalPart& part);

} // namespace TubeCAD::SheetMetalCore::detail
