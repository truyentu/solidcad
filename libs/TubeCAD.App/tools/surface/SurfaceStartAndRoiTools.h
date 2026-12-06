// libs/TubeCAD.App/tools/surface/SurfaceStartAndRoiTools.h
// Layer 4 headless interactive tools for INS-SF-01/F04..F06: Create Primitives, Smart Scan ROI & Auto-Quad Wrap.
#pragma once

#include <surface/SurfaceToolSession.h>

#include <memory>

namespace TubeCAD::App {

class SurfaceCreatePrimitiveTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceCreatePrimitiveTool(std::shared_ptr<SurfaceToolSession> session, int initialTypeIndex = 0);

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
    bool buildPreviewCage(SubDCore::SubDCage& outCage, QString& errOut) const;

    std::shared_ptr<SurfaceToolSession> m_session;
    ToolContext m_ctx;
    int m_primType = 0; // 0=Plane Sheet, 1=Box, 2=Cylinder, 3=Sub-D Loft, 4=Offset Wrap +12mm
    double m_widthMm = 200.0;
    double m_depthMm = 120.0;
    double m_heightMm = 100.0;
    double m_radiusMm = 50.0;
    double m_offsetMm = 12.0;
    int m_uSpans = 6;
    int m_vSpans = 4;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceSmartRoiTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceSmartRoiTool(std::shared_ptr<SurfaceToolSession> session);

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
    SubDCore::SmartRoiOptions buildOptions() const;

    std::shared_ptr<SurfaceToolSession> m_session;
    ToolContext m_ctx;
    int m_mode = 0; // 0=Box, 1=Lasso, 2=Plane Cut, 3=Curved Wand
    double m_maxDihedralDeg = 18.0;
    bool m_antiBleed = true;
    bool m_fillPinholes = true;
    int m_maxPinholeEdges = 30;
    bool m_preserveHoles = true;
    Eigen::Vector3d m_seedPoint = Eigen::Vector3d::Zero();
    bool m_hasSeedPoint = false;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

class SurfaceAutoQuadWrapTool : public IInteractiveTool, public ISurfaceToolMetrics {
public:
    explicit SurfaceAutoQuadWrapTool(std::shared_ptr<SurfaceToolSession> session);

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
    int m_targetQuads = 500;
    double m_creaseDeg = 35.0;
    bool m_alignBoundaries = true;
    bool m_useSymmetryGuide = false;
    QString m_metricText;
    DiagnosticSeverity m_metricSeverity = DiagnosticSeverity::Info;
};

} // namespace TubeCAD::App
