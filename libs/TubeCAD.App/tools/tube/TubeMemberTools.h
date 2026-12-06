// libs/TubeCAD.App/tools/tube/TubeMemberTools.h
#pragma once

#include "CutWeldTubeTool.h"
#include "TubeToolSession.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <Eigen/Core>
#include <QString>
#include <QStringList>

#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::App {

class BentTubeTool : public IInteractiveTool, public ITubeToolMetrics {
public:
    explicit BentTubeTool(std::shared_ptr<TubeToolSession> session);
    ~BentTubeTool() override = default;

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
    bool buildGhostPreview(TubeGhostPreviewData& out) const override;

    void enterEditMode(int memberId, const TubeCore::BentTubeSpec& existingSpec);
    bool isEditMode() const noexcept { return m_editingMemberId > 0; }
    int editingMemberId() const noexcept { return m_editingMemberId; }

private:
    void applyDieByIndex(int index);
    void applyPresetDefaults(int presetIndex);
    TubeCore::BentTubeSpec buildSpec() const;
    QStringList dieChoiceLabels() const;
    void recomputeValidation();
    void updateHighlightsFromReport();
    void resetEditState();

    std::shared_ptr<TubeToolSession> m_session;
    ToolContext m_ctx;

    int m_dieIndex = 0;
    QString m_dieId;
    double m_outerDiameterMm = 38.1;
    double m_wallThicknessMm = 2.5;
    double m_clrMm = 114.0;
    double m_minClampLengthMm = 65.0;
    double m_maxBendAngleDeg = 180.0;

    TubeCore::TubeRole m_role = TubeCore::TubeRole::MainHoop;
    int m_presetIndex = 0;
    double m_widthMm = 400.0;
    double m_heightMm = 300.0;
    double m_legLengthMm = 300.0;
    double m_midFlatMm = 400.0;

    bool m_dimsValid = true;
    bool m_clrValid = true;
    bool m_minClampValid = true;

    std::vector<Eigen::Vector3d> m_pickedPoints;
    TubeCore::BentTubeValidationReport m_lastReport;

    int m_editingMemberId = -1;
    QString m_editingName;
};

} // namespace TubeCAD::App
