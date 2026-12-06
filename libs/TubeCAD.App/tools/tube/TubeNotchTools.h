// libs/TubeCAD.App/tools/tube/TubeNotchTools.h
#pragma once

#include "AutoNotchAllTool.h"
#include "TubeToolSession.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>

#include <Eigen/Core>
#include <QString>
#include <QStringList>

#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::App {

class QuickNotchTool : public IInteractiveTool, public ITubeToolMetrics {
public:
    explicit QuickNotchTool(std::shared_ptr<TubeToolSession> session);
    ~QuickNotchTool() override = default;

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
    bool buildGhostPreview(TubeGhostPreviewData& out) const override;

    // Stage B-4 (B4-03): Instant Branch <-> Header swap (available even when invalid)
    void swapBranchAndHeader();
    int branchId() const noexcept { return m_branchId; }
    int headerId() const noexcept { return m_headerId; }

private:
    void refreshMemberChoices();
    void recomputePreview();
    int memberIndexForId(int id) const;
    TubeCore::NotchRequest buildNotchRequest() const;

    std::shared_ptr<TubeToolSession> m_session;
    ToolContext m_ctx;

    std::vector<int> m_memberIds;
    QStringList m_memberLabels;

    int m_branchId = -1;
    int m_headerId = -1;
    TubeCore::NotchType m_notchType = TubeCore::NotchType::Cope;
    TubeCore::LaserWallMode m_wallMode = TubeCore::LaserWallMode::InnerDiameter;
    double m_weldGapMm = 0.0;
    bool m_weldGapValid = true;
    bool m_flipKeepSide = false;
    bool m_hasPickPoint = false;
    Eigen::Vector3d m_pickPoint = Eigen::Vector3d::Zero();
    int m_pickStep = 0;

    bool m_junctionFound = false;
    double m_previewAngleDeg = 0.0;
    QString m_lastError;
};

} // namespace TubeCAD::App
