// libs/TubeCAD.App/tools/scan/ScanPrepTools.h
// Interactive Layer-4 scan preparation & alignment tools (ZERO VTK / ZERO QtWidgets).
#pragma once

#include "ScanToolState.h"

#include <Eigen/Core>

#include <memory>
#include <vector>

namespace TubeCAD::App {

std::unique_ptr<QUndoCommand> makeClearScanCropCommand(std::shared_ptr<ScanSessionState> state);

class CaliperScaleTool : public IInteractiveTool, public IScanToolMetrics {
public:
    explicit CaliperScaleTool(std::shared_ptr<ScanSessionState> state);
    ~CaliperScaleTool() override = default;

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
    int livePickCount() const override { return m_pickedCount; }

private:
    void seedFromBounds();
    std::shared_ptr<ScanSessionState> m_state;
    Eigen::Vector3d m_pointA = Eigen::Vector3d::Zero();
    Eigen::Vector3d m_pointB = Eigen::Vector3d(100.0, 0.0, 0.0);
    int m_pickedCount = 0;
    double m_realDistMm = 100.0;
    bool m_realDistValid = true;
    bool m_resetScale = false;
    ToolContext m_ctx;
};

class CropBoxTool : public IInteractiveTool, public IScanToolMetrics {
public:
    explicit CropBoxTool(std::shared_ptr<ScanSessionState> state);
    ~CropBoxTool() override = default;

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

private:
    void seedFromState();
    std::shared_ptr<ScanSessionState> m_state;
    bool m_enabled = true;
    bool m_resetFull = false;
    double m_min[3] = {0.0, 0.0, 0.0};
    double m_max[3] = {100.0, 100.0, 100.0};
    bool m_validMin[3] = {true, true, true};
    bool m_validMax[3] = {true, true, true};
    ToolContext m_ctx;
};

class CleanIslandsTool : public IInteractiveTool, public IScanToolMetrics {
public:
    explicit CleanIslandsTool(std::shared_ptr<ScanSessionState> state);
    ~CleanIslandsTool() override = default;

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

private:
    std::shared_ptr<ScanSessionState> m_state;
    double m_minRatioPct = 0.5;
    double m_minTris = 500.0;
    bool m_minRatioValid = true;
    bool m_minTrisValid = true;
    bool m_restoreAll = false;
    ToolContext m_ctx;
};

class Align321Tool : public IInteractiveTool, public IScanToolMetrics {
public:
    explicit Align321Tool(std::shared_ptr<ScanSessionState> state);
    ~Align321Tool() override = default;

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
    int livePickCount() const override { return m_pickedCount; }
    std::vector<std::pair<QString, PropertyValue>> syncedCardProperties() const override;
    QStringList stepChipLabels() const;

private:
    Eigen::Vector3d resolvedPrimaryNormal() const;
    Eigen::Vector3d resolvedSecondaryAxis() const;
    void updateDraftPreview() const;
    std::shared_ptr<ScanSessionState> m_state;
    int m_primaryIndex = 0;   // 0=Z, 1=Y, 2=X, 3=Custom
    int m_secondaryIndex = 0; // 0=X, 1=Y, 2=Z, 3=Custom
    int m_pickedCount = 0;
    Eigen::Vector3d m_customPrimary = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d m_customSecondary = Eigen::Vector3d::UnitX();
    Eigen::Vector3d m_rawP1 = Eigen::Vector3d::Zero();
    Eigen::Vector3d m_rawP2 = Eigen::Vector3d::Zero();
    Eigen::Vector3d m_rawP3 = Eigen::Vector3d::Zero();
    bool m_hasRawP1 = false;
    bool m_hasRawP2 = false;
    bool m_hasRawP3 = false;
    Eigen::Vector3d m_origin = Eigen::Vector3d::Zero();
    bool m_originValid[3] = {true, true, true};
    bool m_flipPrimary = false;
    bool m_resetAlign = false;
    ToolContext m_ctx;
};

class SymmetryPlaneTool : public IInteractiveTool, public IScanToolMetrics {
public:
    explicit SymmetryPlaneTool(std::shared_ptr<ScanSessionState> state);
    ~SymmetryPlaneTool() override = default;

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
    int livePickCount() const override { return m_pickedCount; }
    std::vector<std::pair<QString, PropertyValue>> syncedCardProperties() const override;

private:
    void seedOffsetFromWorldBounds();
    void resolveSeedPoints(Eigen::Vector3d& outLeftRaw, Eigen::Vector3d& outRightRaw) const;
    std::shared_ptr<ScanSessionState> m_state;
    Eigen::Vector3d m_leftWorld = Eigen::Vector3d(-50.0, 0.0, 0.0);
    Eigen::Vector3d m_rightWorld = Eigen::Vector3d(50.0, 0.0, 0.0);
    int m_pickedCount = 0;
    double m_offsetX = 0.0;
    bool m_offsetXValid = true;
    bool m_useIcp = true;
    ToolContext m_ctx;
};

class Measure3DTool : public IInteractiveTool, public IScanToolMetrics {
public:
    explicit Measure3DTool(std::shared_ptr<ScanSessionState> state);
    ~Measure3DTool() override = default;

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
    int livePickCount() const override { return static_cast<int>(m_points.size()); }

private:
    int requiredPointCount() const noexcept { return m_modeIndex == 0 ? 2 : 3; }
    std::shared_ptr<ScanSessionState> m_state;
    int m_modeIndex = 0; // 0=Distance, 1=Angle, 2=3-Pt Radius
    std::vector<Eigen::Vector3d> m_points;
    ToolContext m_ctx;
};

} // namespace TubeCAD::App
