// libs/TubeCAD.App/tools/sheetmetal/SheetCornerAndCutTools.h
// Layer-4 INS-SW-10/11 tools: Closed Corner (30..150 deg UP-03), Welded Corner, Break Corner,
// Corner/Bulge Relief, Normal Cut, Bend Notch (SW 2025/2026), Laser Etch (UP-03) & Unfold/Fold.
// ZERO QtWidgets/VTK.
#pragma once

#include "SheetToolSession.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/SheetMetalCore/SheetCornerReliefOps.h>
#include <TubeCAD/SheetMetalCore/SheetCutEtchNotchOps.h>

#include <memory>

namespace TubeCAD::App {

class SheetCornerOpTool final : public IInteractiveTool, public ISheetToolMetrics {
public:
    enum class Variant { ClosedCorner, WeldedCorner, BreakCorner, CornerRelief };

    SheetCornerOpTool(std::shared_ptr<SheetToolSession> session, Variant variant);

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
    SheetMetalCore::CornerOpResult executeOnPart(SheetMetalCore::SheetMetalPart& part, int opId) const;
    void recomputePreview();

    std::shared_ptr<SheetToolSession> m_session;
    Variant m_variant = Variant::ClosedCorner;
    ToolContext m_ctx;
    int m_flangeAChoice = 0;
    int m_flangeBChoice = 1;
    int m_modeIndex = 0;
    double m_sizeOrGapMm = 0.50;
    double m_depthOrRatio = 1.0;
    bool m_flagA = false; // openBendRegion / stopAtBend / collectAllCorners
    bool m_inputsValid = true;
    SheetMetalCore::CornerOpResult m_previewResult;
};

class SheetCutEtchNotchTool final : public IInteractiveTool, public ISheetToolMetrics {
public:
    enum class Variant { NormalCut, BendNotch, LaserEtch, UnfoldFold };

    SheetCutEtchNotchTool(std::shared_ptr<SheetToolSession> session, Variant variant);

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
    Variant m_variant = Variant::NormalCut;
    ToolContext m_ctx;
    int m_hostFlangeChoice = 0;
    int m_modeIndex = 0;
    double m_dimAMm = 30.0; // length / notch width / text height
    double m_dimBMm = 10.0; // width / notch depth / origin X
    double m_centerXMm = 0.0;
    double m_centerYMm = 0.0;
    bool m_flagA = true; // linkToThickness / collectAllBends
    QString m_etchText = QStringLiteral("BRK-SM1-L");
    bool m_inputsValid = true;
    bool m_previewOk = false;
    QString m_previewMsg;
    TopoDS_Shape m_previewShape;
    std::vector<std::vector<Eigen::Vector3d>> m_previewEtchLines;
};

} // namespace TubeCAD::App
