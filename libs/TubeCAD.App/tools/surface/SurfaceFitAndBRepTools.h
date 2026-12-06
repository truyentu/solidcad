// libs/TubeCAD.App/tools/surface/SurfaceFitAndBRepTools.h
// Layer 4 headless interactive tools for INS-SF-03 & INS-SF-04 (ZERO QtWidgets/VTK, ZERO dead stubs):
//  - SurfaceKeepOutTool (Keep-Out Guard + 4 Wheel Arch Envelopes Q4 + Auto Push-Out)
//  - SurfaceShrinkWrapTool (Shrink Wrap L0/L1, smoothFitRatio, Pin/Free-Pull, Clear to L0)
//  - SurfaceDiagnosticThickenTool (Red Clamped diagnostics, Soft Bevel 2.5 / Rounded / Flat, Mold Offset)
//  - SurfaceOverbuildTrimTool (Overbuild & Trim parametric SurfaceTrimFeature)
//  - SurfaceSplitPanelsTool (Split Panels + Gap 3-5 mm parametric SplitPanelsFeature)
//  - SurfaceFairingBossTool (Hero #17 Up-to-Fairing Boss +0.4 mm embed, hard OuterSkinUntouched lock)
#pragma once

#include <surface/SurfaceToolSession.h>

#include <memory>

namespace TubeCAD::App {

class SurfaceKeepOutTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceKeepOutTool(std::shared_ptr<SurfaceToolSession> session);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;
    QString liveMetricText() const override { return m_metricText; }
    DiagnosticSeverity liveMetricSeverity() const override { return m_metricSeverity; }
private:
    std::shared_ptr<SurfaceToolSession> m_session;
    ToolContext m_ctx;
    double m_minClearanceMm = 10.0;
    bool m_includeThickness = true;
    bool m_enableWheelArches = true;
    SubDCore::WheelArchParams m_wheelParams;
    bool m_runAutoPushOut = false;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceShrinkWrapTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceShrinkWrapTool(std::shared_ptr<SurfaceToolSession> session);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;
    QString liveMetricText() const override { return m_metricText; }
    DiagnosticSeverity liveMetricSeverity() const override { return m_metricSeverity; }
private:
    std::shared_ptr<SurfaceToolSession> m_session;
    ToolContext m_ctx;
    int m_levelIdx = 0; // 0=L0 Fast, 1=L1 Detail Bake
    double m_smoothFitRatio = 0.50;
    double m_maxSearchDistMm = 15.0;
    bool m_respectPinFreePull = true;
    bool m_excludeHoles = true;
    bool m_respectSymmetry = true;
    bool m_clearToL0 = false;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceDiagnosticThickenTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceDiagnosticThickenTool(std::shared_ptr<SurfaceToolSession> session);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;
    QString liveMetricText() const override { return m_metricText; }
    DiagnosticSeverity liveMetricSeverity() const override { return m_metricSeverity; }
private:
    std::shared_ptr<SurfaceToolSession> m_session;
    ToolContext m_ctx;
    double m_thicknessMm = 2.50;
    bool m_inward = true;
    int m_rimProfileIdx = 0; // 0=SoftBevel(2.5), 1=Rounded, 2=Flat
    double m_moldOffsetMm = 0.0;
    bool m_removeThicken = false;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceOverbuildTrimTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceOverbuildTrimTool(std::shared_ptr<SurfaceToolSession> session);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;
    QString liveMetricText() const override { return m_metricText; }
    DiagnosticSeverity liveMetricSeverity() const override { return m_metricSeverity; }
    QString lastDiagnosticCode() const { return m_lastDiagnosticCode; }
    const std::vector<Eigen::Vector3d>& lastOpenEndpointLocations3D() const noexcept { return m_lastOpenEndpoints3D; }
private:
    std::shared_ptr<SurfaceToolSession> m_session;
    ToolContext m_ctx;
    int m_targetFeatureId = -1;
    int m_sketchId = -1;
    int m_projectionMode = 1; // 0=Forward, 1=Bidirectional, 2=CustomDir
    int m_trimAction = 0;     // 0=KeepSelected, 1=RemoveSelected
    double m_fuzzyTolMm = 1e-3;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
    QString m_lastDiagnosticCode;
    std::vector<Eigen::Vector3d> m_lastOpenEndpoints3D;
};

class SurfaceSplitPanelsTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceSplitPanelsTool(std::shared_ptr<SurfaceToolSession> session);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;
    QString liveMetricText() const override { return m_metricText; }
    DiagnosticSeverity liveMetricSeverity() const override { return m_metricSeverity; }
    QString lastDiagnosticCode() const { return m_lastDiagnosticCode; }
    const std::vector<Eigen::Vector3d>& lastOpenEndpointLocations3D() const noexcept { return m_lastOpenEndpoints3D; }
private:
    std::shared_ptr<SurfaceToolSession> m_session;
    ToolContext m_ctx;
    int m_targetFeatureId = -1;
    int m_sketchId = -1;
    double m_panelGapMm = 4.0;
    int m_cornerJoinStyle = 0; // 0=Round, 1=Miter
    int m_projectionMode = 1;  // Bidirectional
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
    QString m_lastDiagnosticCode;
    std::vector<Eigen::Vector3d> m_lastOpenEndpoints3D;
};

class SurfaceFairingBossTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceFairingBossTool(std::shared_ptr<SurfaceToolSession> session);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;
    QString liveMetricText() const override { return m_metricText; }
    DiagnosticSeverity liveMetricSeverity() const override { return m_metricSeverity; }
    double detectedLocalThicknessMm() const;
private:
    std::shared_ptr<SurfaceToolSession> m_session;
    ToolContext m_ctx;
    int m_targetFeatureId = -1;
    int m_sketchId = -1;
    double m_embedMm = 0.40;
    double m_draftAngleDeg = 1.5;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

} // namespace TubeCAD::App
