// libs/TubeCAD.App/tools/sheetmetal/SheetTabSlotAndUnfoldTools.h
// Layer-4 INS-SW-11/12 tools: Tab & Slot (Sheet-to-Sheet & Sheet-to-Tube UP-06),
// Convert to Sheet Metal / Recognize STEP (UP-04) / Insert Bends & Rip,
// Live Press-Brake DFM, 5-Layer DXF Pack, and 0..100% Fold Sim Advisory. ZERO QtWidgets/VTK.
#pragma once

#include "SheetToolSession.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/SheetMetalCore/BendGraphUnfolder.h>
#include <TubeCAD/SheetMetalCore/FoldSimulationEngine.h>
#include <TubeCAD/SheetMetalCore/SheetTabAndSlotBridge.h>

#include <memory>

namespace TubeCAD::App {

class SheetTabAndSlotTool final : public IInteractiveTool, public ISheetToolMetrics {
public:
    explicit SheetTabAndSlotTool(std::shared_ptr<SheetToolSession> session);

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
    bool buildGhostPreview(SheetGhostPreviewData& out) const override;

private:
    SheetMetalCore::SheetTabAndSlotSpec buildSpec() const;
    void recomputePreview();

    std::shared_ptr<SheetToolSession> m_session;
    ToolContext m_ctx;
    int m_targetMode = 0; // 0=Sheet-to-Sheet, 1=Sheet-to-Tube
    int m_tabFlangeChoice = 0;
    int m_edgeIndex = 0;
    int m_spacingMode = 0;
    int m_instanceCount = 3;
    double m_tabLengthMm = 15.0;
    double m_tabHeightMm = 3.0;
    double m_slotClearanceMm = 0.10;
    double m_tabChamferMm = 1.0;
    bool m_inputsValid = true;
    SheetMetalCore::SheetTabAndSlotResult m_previewResult;
};

class SheetStepUnfoldTool final : public IInteractiveTool, public ISheetToolMetrics {
public:
    enum class Variant { ConvertSolid, RecognizeStep, RipInsertBends };

    SheetStepUnfoldTool(std::shared_ptr<SheetToolSession> session, Variant variant);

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
    bool buildGhostPreview(SheetGhostPreviewData& out) const override;

private:
    TopoDS_Shape resolveSourceShape() const;
    void recomputePreview();

    std::shared_ptr<SheetToolSession> m_session;
    Variant m_variant = Variant::RecognizeStep;
    ToolContext m_ctx;
    QString m_stepFilePath;
    double m_thicknessMm = 2.0;
    double m_insideRadiusMm = 2.0;
    double m_ripGapMm = 0.50;
    bool m_keepOriginal = false;
    bool m_inputsValid = true;
    SheetMetalCore::StepUnfoldResult m_previewResult;
};

class SheetEvaluateAndExportTool final : public IInteractiveTool, public ISheetToolMetrics {
public:
    enum class Variant { PressBrakeDfm, DxfPackExport, FoldSimulation };

    SheetEvaluateAndExportTool(std::shared_ptr<SheetToolSession> session, Variant variant);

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
    bool buildGhostPreview(SheetGhostPreviewData& out) const override;

private:
    void recomputePreview();

    std::shared_ptr<SheetToolSession> m_session;
    Variant m_variant = Variant::PressBrakeDfm;
    ToolContext m_ctx;
    double m_foldProgressPct = 65.0;
    int m_punchType = 0; // 0=Gooseneck, 1=Straight
    int m_exportFormat = 0; // 0=5-Layer DXF R12, 1=Unified Shop Pack ZIP
    bool m_forceExportOnSelfIntersect = false;
    bool m_previewOk = false;
    QString m_summaryText;
    SheetMetalCore::FoldSimFrameState m_foldFrame;
    SheetMetalCore::FoldSimCollisionReport m_foldCollision;
    SheetMetalCore::PressBrakeDfmReport m_dfmReport;
};

} // namespace TubeCAD::App
