// libs/TubeCAD.App/tools/sheetmetal/SheetBaseAndRulesTools.h
// Layer-4 INS-SW-09 tools: SheetBaseFlangeTool (Base Flange / Tab + Open Contour + STL FitPlane)
// and SheetShopRulesTool (UP-02 Unified Shop Sheet-Metal Rules). ZERO QtWidgets/VTK.
#pragma once

#include "SheetToolSession.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>

#include <QString>
#include <QStringList>

#include <memory>

namespace TubeCAD::App {

class SheetBaseFlangeTool final : public IInteractiveTool, public ISheetToolMetrics {
public:
    explicit SheetBaseFlangeTool(std::shared_ptr<SheetToolSession> session);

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
    std::vector<std::pair<QString, PropertyValue>> syncedCardProperties() const override;
    void refreshFromAssembly() override;
    bool buildGhostPreview(SheetGhostPreviewData& out) const override;

private:
    SheetMetalCore::ShopRuleSpec effectiveRule() const;
    SheetMetalCore::BaseFlangeSpec buildSpec() const;
    void recomputePreview();

    std::shared_ptr<SheetToolSession> m_session;
    ToolContext m_ctx;
    int m_ruleIndex = 1; // SS400 2.0mm V16
    int m_profileSourceIndex = 0; // 0=Auto Sketch / Open U-Profile, 1=Closed Plate 120x80, 2=Open L-Profile
    int m_directionMode = 0; // 0=Mid-Plane, 1=Blind, 2=Up to STL
    double m_extrudeDepthMm = 80.0;
    double m_thicknessMm = 2.0;
    double m_insideRadiusMm = 2.0;
    bool m_reverseThickness = false;
    bool m_overrideLocal = false;
    double m_localKFactor = 0.42;
    int m_selectedSketchId = -1;
    QString m_hostRefName = QStringLiteral("FitPlane1 (STL)");

    bool m_depthValid = true;
    bool m_thickValid = true;
    bool m_radValid = true;
    bool m_kValid = true;
    SheetMetalCore::BaseFlangeBuildResult m_previewResult;
};

class SheetShopRulesTool final : public IInteractiveTool, public ISheetToolMetrics {
public:
    explicit SheetShopRulesTool(std::shared_ptr<SheetToolSession> session);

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
    std::vector<std::pair<QString, PropertyValue>> syncedCardProperties() const override;
    void refreshFromAssembly() override;

private:
    void loadFromRule(const SheetMetalCore::ShopRuleSpec& rule);
    SheetMetalCore::ShopRuleSpec buildRuleSpec() const;

    std::shared_ptr<SheetToolSession> m_session;
    ToolContext m_ctx;
    int m_presetIndex = 1;
    int m_materialIndex = 0; // 0=SS400, 1=Inox 304, 2=Al 5052, 3=Custom
    double m_thicknessMm = 2.0;
    double m_insideRadiusMm = 2.0;
    double m_vDieWidthMm = 16.0;
    int m_allowanceMethodIndex = 0;
    double m_kFactor = 0.42;
    int m_reliefShapeIndex = 0; // 0=Obround, 1=Rectangular, 2=Tear, 3=Circular
    double m_cornerGapMm = 0.50;
    bool m_syncAllBends = true;
    bool m_inputsValid = true;
};

} // namespace TubeCAD::App
