// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/BaseFlangeBuilder.h
// Layer 2 Base Flange / Tab (Closed Sketch + Open Contour Flange + STL FitPlane host).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Scan/ScanPrimitiveFitter.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {
class Sketch;
} // namespace TubeCAD::Model

namespace TubeCAD::SheetMetalCore {

struct BaseFlangeBuildResult {
    bool valid = false;
    QString errorCode;
    QString errorMessage;
    TopoDS_Shape foldedShape;
    std::vector<BendNode> bendNodes;
    std::vector<FlangeFaceNode> flangeTree;
    FlatBlankMetrics flatMetrics;
};

class BaseFlangeBuilder {
public:
    static Geometry::Plane planeFromScanFit(const Scan::PlaneFitResult& fit, bool* outValid = nullptr);

    static bool extractSpecFromSketch(const Model::Sketch& sketch,
                                      BaseFlangeSpec& outSpec,
                                      QString* errorOut = nullptr);

    static BaseFlangeBuildResult build(const BaseFlangeSpec& spec,
                                       const ShopRuleSpec& rule,
                                       int sourceOpId = 1,
                                       const std::vector<BendLocalOverride>& bendOverrides = {});

    static BaseFlangeBuildResult buildFromSketch(const Model::Sketch& sketch,
                                                 const ShopRuleSpec& rule,
                                                 double extrudeDepthMm = 80.0,
                                                 bool midPlane = true,
                                                 bool reverseThicknessSide = false,
                                                 const QString& hostReferenceName = QString(),
                                                 int sourceOpId = 1);
};

} // namespace TubeCAD::SheetMetalCore
