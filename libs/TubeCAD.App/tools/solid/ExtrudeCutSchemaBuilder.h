// libs/TubeCAD.App/tools/solid/ExtrudeCutSchemaBuilder.h
#pragma once

#include <TubeCAD/App/Commands/PropertySchema.h>

#include <QString>

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::App {

struct ExtrudeCutUiSnapshot {
    bool isCut = false;
    int directionIndex = 0;    // 0: Normal, 1: Symmetric, 2: TwoSides, 3: Up to STL, 4: Up to Body
    int cutEndCondition = 0;   // 0: Blind, 1: ThroughAll (1-dir), 2: ThroughAllBoth (2-dir)
    int contourChoice = 0;
    double fromOffsetMm = 0.0;
    double depthMm = 20.0;
    double depth2Mm = 0.0;
    double weldGapMm = 1.5;
    double draftAngleDeg = 0.0;
    bool draftOutward = false;
    bool thinEnabled = false;
    int thinMode = 1;          // 0: OneDirection, 1: MidPlane, 2: TwoDirection
    double thinThicknessMm = 2.0;
    double thinThickness2Mm = 2.0;
    bool mergeResult = true;
    bool flip = false;
    bool flipSideToCut = false;
    int selectedSketchId = -1;
    DiagnosticSeverity liveSeverity = DiagnosticSeverity::Info;
    QString liveText;
};

PropertySchema buildExtrudeCutPropertySchema(
    Model::PartDocument* document,
    const ExtrudeCutUiSnapshot& state);

} // namespace TubeCAD::App
