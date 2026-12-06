// libs/TubeCAD.App/tools/solid/ExtrudeCutSchemaBuilder.cpp
#include "ExtrudeCutSchemaBuilder.h"
#include "SolidToolHelpers.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <algorithm>

namespace TubeCAD::App {

PropertySchema buildExtrudeCutPropertySchema(
    Model::PartDocument* document,
    const ExtrudeCutUiSnapshot& s)
{
    PropertySchema schema;
    schema.addField(SegmentedToggleField{
        QStringLiteral("operation"), QStringLiteral("Operation"),
        {QStringLiteral("Boss"), QStringLiteral("Cut")}, s.isCut ? 1 : 0});

    if (s.isCut) {
        schema.addField(SegmentedToggleField{
            QStringLiteral("cutEndCondition"), QStringLiteral("End Condition"),
            {QStringLiteral("Blind"), QStringLiteral("Through All"), QStringLiteral("Through All - Both")},
            std::clamp(s.cutEndCondition, 0, 2)});
    }

    schema.addField(SegmentedToggleField{
        QStringLiteral("direction"), QStringLiteral("Direction"),
        s.isCut
            ? QStringList{QStringLiteral("Normal"), QStringLiteral("Symmetric"), QStringLiteral("TwoSides")}
            : QStringList{QStringLiteral("Normal"), QStringLiteral("Symmetric"),
                          QStringLiteral("TwoSides"), QStringLiteral("Up to STL"), QStringLiteral("Up to Body")},
        std::clamp(s.directionIndex, 0, s.isCut ? 2 : 4)});

    QStringList contourOpts{QStringLiteral("All")};
    if (Model::Sketch* sk = findTargetSketch(document, s.selectedSketchId)) {
        const size_t n = sk->closedProfiles().size();
        for (size_t i = 0; i < std::min<size_t>(n, 6); ++i) {
            contourOpts.append(QStringLiteral("C%1").arg(i + 1));
        }
    }
    schema.addField(SegmentedToggleField{
        QStringLiteral("contourChoice"), QStringLiteral("Selected Contours"),
        contourOpts, std::clamp<int>(s.contourChoice, 0, static_cast<int>(contourOpts.size()) - 1)});

    schema.addField(NumericExprField{
        QStringLiteral("fromOffsetMm"), QStringLiteral("From Offset"),
        QStringLiteral("mm"), -10000.0, 10000.0, 1.0, s.fromOffsetMm});
    schema.addField(NumericExprField{
        QStringLiteral("depth"), QStringLiteral("Depth"),
        QStringLiteral("mm"), 0.001, 100000.0, 1.0, s.depthMm});
    schema.addField(NumericExprField{
        QStringLiteral("depth2"), QStringLiteral("Depth 2"),
        QStringLiteral("mm"), 0.0, 100000.0, 1.0, s.depth2Mm});

    if (!s.isCut) {
        schema.addField(NumericExprField{
            QStringLiteral("weldGapMm"), QStringLiteral("Weld Gap"),
            QStringLiteral("mm"), 0.0, 50.0, 0.5, s.weldGapMm});
        schema.addField(NumericExprField{
            QStringLiteral("draftAngle"), QStringLiteral("Draft Angle"),
            QStringLiteral("deg"), 0.0, 85.0, 1.0, s.draftAngleDeg});
        schema.addField(CheckboxField{
            QStringLiteral("draftOutward"), QStringLiteral("Draft Outward"), s.draftOutward});
        schema.addField(CheckboxField{
            QStringLiteral("thinEnabled"), QStringLiteral("Thin Feature"), s.thinEnabled});
        schema.addField(SegmentedToggleField{
            QStringLiteral("thinMode"), QStringLiteral("Thin Mode"),
            {QStringLiteral("One-Dir"), QStringLiteral("Mid-Plane"), QStringLiteral("Two-Dir")},
            std::clamp(s.thinMode, 0, 2)});
        schema.addField(NumericExprField{
            QStringLiteral("thinThicknessMm"), QStringLiteral("Wall T1"),
            QStringLiteral("mm"), 0.1, 500.0, 0.5, s.thinThicknessMm});
        schema.addField(NumericExprField{
            QStringLiteral("thinThickness2Mm"), QStringLiteral("Wall T2"),
            QStringLiteral("mm"), 0.1, 500.0, 0.5, s.thinThickness2Mm});
        schema.addField(CheckboxField{
            QStringLiteral("mergeResult"), QStringLiteral("Merge Result (Fuse Body)"), s.mergeResult});
    } else {
        schema.addField(CheckboxField{
            QStringLiteral("flipSideToCut"), QStringLiteral("Flip Side to Cut"), s.flipSideToCut});
    }

    schema.addField(CheckboxField{
        QStringLiteral("flip"), QStringLiteral("Flip Direction"), s.flip});
    schema.addField(LiveMetricBanner{
        QStringLiteral("status"), QStringLiteral("Preview"),
        s.liveSeverity, s.liveText});
    return schema;
}

} // namespace TubeCAD::App
