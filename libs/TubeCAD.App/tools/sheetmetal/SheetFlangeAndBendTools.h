// libs/TubeCAD.App/tools/sheetmetal/SheetFlangeAndBendTools.h
// Layer-4 INS-SW-10 tools: Edge Flange (5 Positions, 3 Datums, Auto-Miter, Up-to-STL),
// Miter Flange, Hem (4 styles), Jog (Fix Projected Length), and Sketched Bend. ZERO QtWidgets/VTK.
#pragma once

#include "SheetToolSession.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/HemBuilder.h>
#include <TubeCAD/SheetMetalCore/JogAndSketchedBendBuilder.h>
#include <TubeCAD/SheetMetalCore/MiterFlangeBuilder.h>

#include <memory>

namespace TubeCAD::App {

class SheetEdgeFlangeTool final : public IInteractiveTool, public ISheetToolMetrics {
public:
    explicit SheetEdgeFlangeTool(std::shared_ptr<SheetToolSession> session);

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
    void refreshFromAssembly() override;
    bool buildGhostPreview(SheetGhostPreviewData& out) const override;

private:
    SheetMetalCore::EdgeFlangeSpec buildSpec() const;
    SheetMetalCore::EdgeFlangeScanTarget buildScanTarget() const;
    void recomputePreview();

    std::shared_ptr<SheetToolSession> m_session;
    ToolContext m_ctx;
    int m_parentFlangeChoice = 0;
    int m_edgeMode = 0; // 0=Edge 0, 1=Edge 1, 2=Edge 2, 3=Edge 3, 4=Adjacent Pair (0+1 Auto-Miter), 5=All 4 Edges
    double m_angleDeg = 90.0;
    double m_lengthMm = 45.0;
    int m_lengthDatum = 0;
    int m_flangePosition = 0;
    int m_endCondition = 0; // 0=Blind, 1=Up to Vertex, 2=Up to Edge Merge, 3=Up to STL
    double m_weldGapMm = 1.0;
    int m_direction = 0; // 0=Up, 1=Down
    bool m_autoMiter = true;
    double m_miterGapMm = 0.50;
    bool m_inputsValid = true;
    SheetMetalCore::EdgeFlangeResult m_previewResult;
};

class SheetMiterFlangeTool final : public IInteractiveTool, public ISheetToolMetrics {
public:
    explicit SheetMiterFlangeTool(std::shared_ptr<SheetToolSession> session);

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
    SheetMetalCore::MiterFlangeSpec buildSpec() const;
    void recomputePreview();

    std::shared_ptr<SheetToolSession> m_session;
    ToolContext m_ctx;
    int m_parentFlangeChoice = 0;
    int m_chainMode = 0; // 0=2 Adjacent Edges (0,1), 1=3-Sided U Chain (0,1,2), 2=All 4 Edges
    double m_leg1HeightMm = 25.0;
    double m_leg2ReturnMm = 15.0;
    int m_flangePosition = 0;
    double m_gapMm = 0.50;
    int m_direction = 0;
    bool m_inputsValid = true;
    SheetMetalCore::MiterFlangeResult m_previewResult;
};

class SheetHemTool final : public IInteractiveTool, public ISheetToolMetrics {
public:
    SheetHemTool(std::shared_ptr<SheetToolSession> session,
                 SheetMetalCore::HemType initialType = SheetMetalCore::HemType::Open,
                 QString overrideCmdId = QStringLiteral("sheet.hem"));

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
    SheetMetalCore::HemSpec buildSpec() const;
    void recomputePreview();

    std::shared_ptr<SheetToolSession> m_session;
    QString m_cmdId;
    ToolContext m_ctx;
    int m_parentFlangeChoice = 0;
    int m_edgeIndex = 0;
    int m_hemType = 1;
    int m_hemPosition = 0;
    int m_direction = 0;
    double m_lengthMm = 12.0;
    double m_gapMm = 1.50;
    double m_angleDeg = 210.0;
    double m_radiusMm = 1.50;
    bool m_inputsValid = true;
    SheetMetalCore::HemResult m_previewResult;
};

class SheetJogAndSketchedBendTool final : public IInteractiveTool, public ISheetToolMetrics {
public:
    enum class Mode { Jog, SketchedBend };

    SheetJogAndSketchedBendTool(std::shared_ptr<SheetToolSession> session, Mode mode);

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
    Mode m_mode = Mode::Jog;
    ToolContext m_ctx;
    int m_hostFlangeChoice = 0;
    double m_lineOffsetXMm = 50.0;
    double m_offsetDistanceMm = 12.0;
    double m_bendAngleDeg = 90.0;
    int m_dimMode = 0;
    int m_positionMode = 0;
    int m_direction = 0;
    bool m_fixProjectedLength = true;
    bool m_inputsValid = true;
    SheetMetalCore::JogOrSketchedBendResult m_previewResult;
};

} // namespace TubeCAD::App
