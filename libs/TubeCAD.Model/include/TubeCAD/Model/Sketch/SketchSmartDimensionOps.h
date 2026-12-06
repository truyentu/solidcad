// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchSmartDimensionOps.h
// Layer 2 pure math & classification for non-blocking multi-entity Smart Dimension (0% VTK / QtWidgets / QtGui).
#pragma once

#include <TubeCAD/Model/Sketch/DimensionInfo.h>
#include <QString>

namespace TubeCAD::Model {

class Sketch;

enum class SmartDimOrientation {
    Auto,
    Horizontal,
    Vertical,
    Aligned
};

struct SmartDimPreview {
    bool valid = false;
    DimensionType type = DimensionType::Distance;
    int entity1Id = -1;
    int entity2Id = -1;

    double measuredValue = 0.0;
    double constraintSign = 1.0;
    bool angleSupplementary = false;
    int anchorMode1 = 0; // 0=Center/Default, 1=Min, 2=Max
    int anchorMode2 = 0;

    // 2D sketch coordinates for visual extension/dimension lines and text
    double anchor1X = 0.0;
    double anchor1Y = 0.0;
    double anchor2X = 0.0;
    double anchor2Y = 0.0;
    double dimLine1X = 0.0;
    double dimLine1Y = 0.0;
    double dimLine2X = 0.0;
    double dimLine2Y = 0.0;
    double textX = 0.0;
    double textY = 0.0;

    // Angle arc visualization
    double vertexX = 0.0;
    double vertexY = 0.0;
    double arcRadius = 0.0;
    double arcStartRad = 0.0;
    double arcSweepRad = 0.0;

    bool isDiametralCrossed = false;
    bool isDriven = false;
    QString labelText;
};

class SketchSmartDimensionOps {
public:
    // Exact SolveSpace 2D signed point-to-line distance (constrainteq.cpp:107-123)
    static double signedPointLineDistance(double px, double py,
                                          double x1, double y1,
                                          double x2, double y2);

    // Detect Min (1) vs Max (2) rim anchor when Shift is held on a Circle/Arc
    static int detectRimAnchorMode(const Sketch& sk,
                                   int roundEntityId,
                                   double clickX,
                                   double clickY,
                                   int otherEntityId,
                                   bool shiftHeld);

    // Classify 1-entity or 2-entity Smart Dimension preview dynamically from cursor position
    static SmartDimPreview classifyPreview(const Sketch& sk,
                                           int entity1Id,
                                           int entity2Id,
                                           double cursorX,
                                           double cursorY,
                                           SmartDimOrientation lockedOrientation = SmartDimOrientation::Auto,
                                           int anchorMode1 = 0,
                                           int anchorMode2 = 0);

    // Commit a preview as a Driving or Driven DimensionInfo on the Sketch
    static int commitPreviewDimension(Sketch& sk,
                                      const SmartDimPreview& preview,
                                      double overrideValue,
                                      const QString& expression = QString(),
                                      bool asDriven = false);

    // Reconstruct exact 2D dimension lines / angle arc geometry for a committed DimensionInfo
    static bool computeDimensionGeometry(const Sketch& sk,
                                         const DimensionInfo& dim,
                                         SmartDimPreview& outGeom);

    static QString formatPreviewLabel(DimensionType type, double value, bool isDriven = false);
};

} // namespace TubeCAD::Model
