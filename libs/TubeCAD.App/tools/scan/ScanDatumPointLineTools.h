// libs/TubeCAD.App/tools/scan/ScanDatumPointLineTools.h
// Layer-3 interactive 3D Reference Point (6 modes) and Reference Axis (5 modes) tools (ZERO VTK / ZERO QtWidgets).
#pragma once

#include "ScanDatumTools.h"
#include <TubeCAD/Model/Features/ReferenceDatumSolver.h>

#include <Eigen/Core>

#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::App {

std::unique_ptr<QUndoCommand> makeAddDatumPointCommand(
    std::weak_ptr<ScanSessionState> state, QString name, const Eigen::Vector3d& posWorld);

class DatumPointTool : public ScanDatumToolBase {
public:
    explicit DatumPointTool(std::shared_ptr<ScanSessionState> state);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;
    QString liveMetricKey() const override { return QStringLiteral("point_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;
    int livePickCount() const override { return static_cast<int>(m_pickedWorldPts.size() + m_typedRefs.size()); }
    std::vector<std::pair<QString, PropertyValue>> syncedCardProperties() const override;

    int modeIndex() const noexcept { return m_modeIndex; }
    void addTypedReference(const Model::DatumRefInput& ref);

private:
    bool computePoint(Eigen::Vector3d& outPos, QString& errCode, QString& errMsg) const;
    void syncDraftPreview() const;

    int m_modeIndex = 0; // 0=Surface/XYZ, 1=Midpoint, 2=ArcCenter, 3=CenterOfFace, 4=Intersection, 5=AlongCurve%
    double m_xMm = 0.0, m_yMm = 0.0, m_zMm = 0.0;
    double m_alongPercent = 50.0;
    bool m_xValid = true, m_yValid = true, m_zValid = true;
    bool m_hasManualEdit = false, m_syncCoords = false;
    std::vector<Eigen::Vector3d> m_pickedWorldPts;
    std::vector<Model::DatumRefInput> m_typedRefs;
};

class DatumLineTool : public ScanDatumToolBase {
public:
    explicit DatumLineTool(std::shared_ptr<ScanSessionState> state);
    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;
    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;
    QString liveMetricKey() const override { return QStringLiteral("line_status"); }
    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;
    int livePickCount() const override { return static_cast<int>(m_pickedWorldPts.size() + m_typedRefs.size()); }
    std::vector<std::pair<QString, PropertyValue>> syncedCardProperties() const override;

    int modeIndex() const noexcept { return m_modeIndex; }
    void addTypedReference(const Model::DatumRefInput& ref);

private:
    bool computeSegment(Eigen::Vector3d& p1, Eigen::Vector3d& p2, QString& errCode, QString& errMsg) const;
    void syncDraftPreview() const;

    int m_modeIndex = 0; // 0=TwoPoints, 1=Cyl/ConeFace, 2=TwoPlanes, 3=LinearEdge, 4=PointAndFace
    double m_p1x = 0.0, m_p1y = 0.0, m_p1z = 0.0;
    double m_p2x = 100.0, m_p2y = 0.0, m_p2z = 0.0;
    bool m_p1xValid = true, m_p1yValid = true, m_p1zValid = true;
    bool m_p2xValid = true, m_p2yValid = true, m_p2zValid = true;
    bool m_hasManualEdit = false, m_syncCoords = false;
    std::vector<Eigen::Vector3d> m_pickedWorldPts;
    std::vector<Model::DatumRefInput> m_typedRefs;
};

} // namespace TubeCAD::App
