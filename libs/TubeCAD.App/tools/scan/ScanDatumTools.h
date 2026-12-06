// libs/TubeCAD.App/tools/scan/ScanDatumTools.h
// Layer-4 interactive STL datum fitting, construction & live section tools (ZERO VTK / ZERO QtWidgets).
#pragma once

#include "ScanToolState.h"

#include <Eigen/Core>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace TubeCAD::App {

bool sliceScanSessionWithPlane(ScanSessionState& state, const Eigen::Vector3d& planeOriginWorld,
                               const Eigen::Vector3d& planeNormalWorld, bool autoClip);
QString nextUniqueDatumPlaneName(const Model::PartDocument* doc, const QString& prefix);
std::unique_ptr<QUndoCommand> makeAddDatumPlaneCommand(std::weak_ptr<ScanSessionState> state, QString name,
                                                       const Geometry::Plane& plane, bool updateLastFitted);
std::unique_ptr<QUndoCommand> makeAddDatumAxisCommand(std::weak_ptr<ScanSessionState> state, QString name,
                                                      const Eigen::Vector3d& origin, const Eigen::Vector3d& dir,
                                                      double radiusMm, QString kind);
std::vector<uint32_t> collectScanBrushTriangles(const ScanSessionState& state, const std::vector<Eigen::Vector3d>& seedsRaw,
                                                double rawRadius, double maxFacingDeg, size_t minNeeded, size_t maxTris);

class ScanDatumToolBase : public IInteractiveTool, public IScanToolMetrics {
public:
    explicit ScanDatumToolBase(std::shared_ptr<ScanSessionState> state) : m_state(std::move(state)) {}
    ~ScanDatumToolBase() override = default;
    bool isReadyToPreview() const override { const auto s = validate(); return s.valid && !s.hasErrors(); }

protected:
    std::shared_ptr<ScanSessionState> m_state;
    ToolContext m_ctx;
};

class FitPlaneTool : public ScanDatumToolBase {
public:
    explicit FitPlaneTool(std::shared_ptr<ScanSessionState> state);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;
    QString liveMetricKey() const override { return QStringLiteral("fit_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;
    int livePickCount() const override { return m_pickCount; }

    bool hasFit() const noexcept { return m_hasFit; }
    Eigen::Vector3d fittedOriginWorld() const noexcept { return m_originWorld; }
    Eigen::Vector3d fittedNormalWorld() const noexcept { return m_normalWorld; }
    Geometry::Plane fittedPlaneWorld() const
    {
        return Geometry::Plane(
            Geometry::Point3(m_originWorld.x(), m_originWorld.y(), m_originWorld.z()),
            Geometry::Vector3(m_normalWorld.x(), m_normalWorld.y(), m_normalWorld.z()),
            Geometry::Vector3(m_uWorld.x(), m_uWorld.y(), m_uWorld.z()));
    }

private:
    void recomputeFit();
    int m_modeIndex = 0; // 0=Magic Wand, 1=Paint Brush, 2=3-Point
    double m_searchRadiusMm = 25.0, m_maxAngleDeg = 15.0;
    bool m_radiusValid = true, m_angleValid = true, m_hasFit = false;
    int m_pickCount = 0;
    std::vector<Eigen::Vector3d> m_pickedWorldPts, m_seedRawPts;
    std::vector<std::optional<uint32_t>> m_seedTris;
    QString m_fitError;
    Eigen::Vector3d m_originWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d m_normalWorld = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d m_uWorld = Eigen::Vector3d::UnitX();
    double m_rmsMm = 0.0, m_inlierRatio = 0.0;
    size_t m_inlierCount = 0;
};

class FitCylinderTool : public ScanDatumToolBase {
public:
    explicit FitCylinderTool(std::shared_ptr<ScanSessionState> state);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;
    QString liveMetricKey() const override { return QStringLiteral("cyl_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;
    int livePickCount() const override { return static_cast<int>(m_seedRawPts.size()); }

    bool hasFit() const noexcept { return m_hasFit; }
    Eigen::Vector3d fittedAxisStartWorld() const noexcept { return m_axisStartWorld; }
    Eigen::Vector3d fittedAxisEndWorld() const noexcept { return m_axisEndWorld; }
    double fittedDiameterMm() const noexcept { return m_radiusMm * 2.0; }

private:
    void recomputeFit();
    double m_searchRadiusMm = 40.0, m_lockDiaMm = 0.0;
    bool m_radiusValid = true, m_lockDiaValid = true, m_hasFit = false;
    std::vector<Eigen::Vector3d> m_seedRawPts;
    QString m_fitError, m_warningCode;
    Eigen::Vector3d m_axisOriginWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d m_axisDirWorld = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d m_axisStartWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d m_axisEndWorld = Eigen::Vector3d(0.0, 0.0, 50.0);
    double m_radiusMm = 0.0, m_rmsMm = 0.0, m_arcDeg = 0.0;
};

class StudBoltTool : public ScanDatumToolBase {
public:
    explicit StudBoltTool(std::shared_ptr<ScanSessionState> state);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;
    QString liveMetricKey() const override { return QStringLiteral("stud_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;
    int livePickCount() const override { return m_hasSeed ? 1 : 0; }

private:
    void recomputeFit();
    double m_searchRadiusMm = 25.0;
    bool m_radiusValid = true, m_hasSeed = false, m_hasFit = false;
    Eigen::Vector3d m_seedRawPt = Eigen::Vector3d::Zero();
    QString m_fitError, m_threadLabel;
    Eigen::Vector3d m_baseWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d m_axisWorld = Eigen::Vector3d::UnitZ();
    double m_shaftRadiusMm = 0.0, m_rmsMm = 0.0;
};

class SphereTargetTool : public ScanDatumToolBase {
public:
    explicit SphereTargetTool(std::shared_ptr<ScanSessionState> state);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;
    QString liveMetricKey() const override { return QStringLiteral("sphere_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;
    int livePickCount() const override { return static_cast<int>(m_seedRawPts.size()); }

private:
    void recomputeFit();
    double m_searchRadiusMm = 25.0;
    bool m_radiusValid = true, m_hasFit = false;
    std::vector<Eigen::Vector3d> m_seedRawPts;
    QString m_fitError;
    Eigen::Vector3d m_centerWorld = Eigen::Vector3d::Zero();
    double m_radiusMm = 0.0, m_rmsMm = 0.0;
};

class LiveSectionTool : public ScanDatumToolBase {
public:
    explicit LiveSectionTool(std::shared_ptr<ScanSessionState> state);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;
    QString liveMetricKey() const override { return QStringLiteral("slice_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;
    std::vector<std::pair<QString, PropertyValue>> syncedCardProperties() const override;
    std::vector<SliderRangeSync> syncedSliderRanges() const override;

private:
    void seedFromBounds(bool resetOffset);
    void updateLiveSlice();
    int m_axisIndex = 0; // 0=XY(Z), 1=XZ(Y), 2=YZ(X)
    double m_offsetMm = 0.0, m_sliderMin = -300.0, m_sliderMax = 300.0;
    bool m_offsetValid = true, m_autoClip = true, m_keepActive = true, m_hasSavedState = false;
    QString m_syncKey;
    LiveSectionState m_savedState;
};

} // namespace TubeCAD::App

#include "ScanConstructPlaneTool.h"
