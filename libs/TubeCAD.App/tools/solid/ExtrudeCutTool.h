// libs/TubeCAD.App/tools/solid/ExtrudeCutTool.h
#pragma once

#include "SolidToolHelpers.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <scan/ScanToolState.h>

#include <QPointer>
#include <QString>

#include <TopoDS_Shape.hxx>

#include <memory>
#include <vector>

namespace TubeCAD::Model {
class CutExtrudeFeature;
class ExtrudeFeature;
class IFeature;
class PartDocument;
class Sketch;
}

namespace TubeCAD::App {

class ExtrudeCutTool : public IInteractiveTool, public ISolidToolMetrics {
public:
    explicit ExtrudeCutTool(
        Model::PartDocument* document,
        bool defaultCut = false,
        std::shared_ptr<ScanSessionState> scanState = nullptr);
    ~ExtrudeCutTool() override = default;

    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;

    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;

    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;
    TopoDS_Shape buildPreviewShape(bool& outIsCut) const override;

    int targetSketchId() const { return m_selectedSketchId; }
    int directionIndex() const { return m_directionIndex; }
    int cutEndCondition() const { return m_cutEndCondition; }
    bool isCutMode() const { return m_isCut; }
    bool isFlipped() const { return m_flip; }
    bool isFlipSideToCut() const { return m_flipSideToCut; }
    double depthMm() const { return m_depth; }
    void toggleSelectedContourIndex(int profileIdx);
    const std::vector<int>& selectedContourIndices() const { return m_selectedContours; }
    void setExternalUpToBodyShape(const TopoDS_Shape& shape, const QString& label);

private:
    bool hasValidScanBvh() const;
    void configureExtrudeFeature(Model::ExtrudeFeature& extrude, Model::Sketch* sketch) const;
    void configureCutExtrudeFeature(
        Model::CutExtrudeFeature& cut, Model::Sketch* sketch, Model::IFeature* target) const;

    QPointer<Model::PartDocument> m_document;
    std::shared_ptr<ScanSessionState> m_scanState;
    bool m_defaultCut = false;
    bool m_isCut = false;
    int m_directionIndex = 0;  // 0: Normal, 1: Symmetric, 2: TwoSides, 3: Up to STL, 4: Up to Body
    int m_cutEndCondition = 0; // 0: Blind, 1: ThroughAll (1-dir), 2: ThroughAllBoth (2-dir)
    int m_contourChoice = 0;   // 0: All Contours (or viewport multi-select), 1..N: specific contour
    std::vector<int> m_selectedContours;
    double m_fromOffsetMm = 0.0;
    double m_depth = 20.0;
    double m_depth2 = 0.0;
    double m_weldGapMm = 1.5;
    double m_draftAngleDeg = 0.0;
    bool m_draftOutward = false;
    bool m_thinEnabled = false;
    int m_thinMode = 1;        // 0: OneDirection, 1: MidPlane, 2: TwoDirection
    double m_thinThicknessMm = 2.0;
    double m_thinThickness2Mm = 2.0;
    bool m_fromOffsetValid = true;
    bool m_depthValid = true;
    bool m_depth2Valid = true;
    bool m_weldGapValid = true;
    bool m_draftValid = true;
    bool m_thin1Valid = true;
    bool m_thin2Valid = true;
    bool m_mergeResult = true;
    bool m_flip = false;
    bool m_flipSideToCut = false;
    int m_selectedSketchId = -1;
    int m_selectedTargetFeatureId = -1;
    TopoDS_Shape m_externalUpToBodyShape;
    QString m_externalUpToBodyLabel;
    ToolContext m_ctx;
};

} // namespace TubeCAD::App
