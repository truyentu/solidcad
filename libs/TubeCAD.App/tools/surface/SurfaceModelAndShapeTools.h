// libs/TubeCAD.App/tools/surface/SurfaceModelAndShapeTools.h
// Layer 4 headless interactive tools for INS-SF-02/F01..F08: Edit Cage, Quad Draw, Loop/Knife,
// Bridge/Fill, Return Flange, Crease Brush, Live Symmetry & Flatten/Pin/CAD Match (ZERO QtWidgets/VTK).
#pragma once

#include <surface/SurfaceToolSession.h>

#include <memory>

namespace TubeCAD::App {

class SurfaceEditCageTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceEditCageTool(std::shared_ptr<SurfaceToolSession> session);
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
    double m_deltaNormalMm = 0.0;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceQuadDrawTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceQuadDrawTool(std::shared_ptr<SurfaceToolSession> session);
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
    int m_mode = 0; // 0=Draw Quad (4 pts), 1=Wrap Around Tube
    double m_weldTolMm = 1.5;
    double m_wrapRadiusMm = 24.0;
    double m_wrapLengthMm = 120.0;
    std::vector<Eigen::Vector3d> m_pickedPts;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceLoopKnifeTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceLoopKnifeTool(std::shared_ptr<SurfaceToolSession> session);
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
    int m_opMode = 0; // 0=Insert Edge Loop, 1=Offset Loop, 2=Chamfer Edge
    double m_slideRatio = 0.50;
    bool m_snapMidpoint = true;
    double m_widthMm = 4.0;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceBridgeFillTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceBridgeFillTool(std::shared_ptr<SurfaceToolSession> session);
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
    int m_action = 0; // 0=Subdivide, 1=Dissolve, 2=Delete, 3=Merge Verts, 4=Flip Normals
    int m_segments = 2;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceReturnFlangeTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceReturnFlangeTool(std::shared_ptr<SurfaceToolSession> session);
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
    double m_widthMm = 20.0;
    double m_foldAngleDeg = 90.0;
    bool m_foldInward = true;
    double m_creasePct = 60.0;
    bool m_draftSafe = true;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceCreaseBrushTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceCreaseBrushTool(std::shared_ptr<SurfaceToolSession> session);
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
    int m_presetIdx = 2; // 0=0%, 1=30%, 2=60%, 3=100%
    bool m_autoFadeDarts = true;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceLiveSymmetryTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceLiveSymmetryTool(std::shared_ptr<SurfaceToolSession> session);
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
    int m_planeIdx = 0; // 0=YZ (X=0), 1=XZ (Y=0), 2=XY (Z=0)
    double m_weldTolMm = 0.50;
    bool m_lockG1 = true;
    bool m_keepBothOnDisable = true;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceFlattenPinMatchTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceFlattenPinMatchTool(std::shared_ptr<SurfaceToolSession> session);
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
    int m_modeIdx = 0; // 0=Flatten SubDFlatPad, 1=Assign Pin Zone, 2=Assign Free-Pull Zone, 3=Clear Zone, 4=CAD Match G0/G1
    int m_planeMode = 0; // 0=BestFit, 1=WorldX, 2=WorldY, 3=WorldZ
    bool m_cadMatchG1 = true;
    bool m_cadMatchKnit = false;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

} // namespace TubeCAD::App
