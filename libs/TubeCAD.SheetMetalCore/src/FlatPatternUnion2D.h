// libs/TubeCAD.SheetMetalCore/src/FlatPatternUnion2D.h
// Internal Layer 2 Z=0 2D planar boolean union & bend-notch cutout helpers for FlatPatternEngine.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/SheetMetalCore/SheetMetalGeometryTypes.h>

#include <vector>

namespace TubeCAD::SheetMetalCore::detail {

Poly2D buildBendNotchCutPoly(Vec2 edgeEndPt,
                             Vec2 inwardAlongBend,
                             Vec2 perpDir,
                             const BendNotchRecord& nr);

Poly2D computeMergedOuterBoundary2D(const std::vector<Poly2D>& positivePolys,
                                    const std::vector<Poly2D>& notchCutPolys);

} // namespace TubeCAD::SheetMetalCore::detail
