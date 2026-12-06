// libs/TubeCAD.App/tools/tube/TubeEndCapTool.h
// Layer-4 headless interactive Weldment Tube End Cap tool (INS-SW-07 F04 — ZERO VTK/QtWidgets).
#pragma once

#include "TubeToolSession.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/TubeCore/TubeEndCapBuilder.h>

#include <QString>
#include <QStringList>

#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::App {

class TubeEndCapTool : public IInteractiveTool, public ITubeToolMetrics {
public:
    explicit TubeEndCapTool(std::shared_ptr<TubeToolSession> session);
    ~TubeEndCapTool() override = default;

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

private:
    void refreshMemberChoices();
    void updateLiveCapPreview();
    int memberIndexForId(int id) const;

    std::shared_ptr<TubeToolSession> m_session;
    ToolContext m_ctx;

    std::vector<int> m_memberIds;
    QStringList m_memberLabels;

    int m_sourceMemberId = -1;
    int m_endChoice = 0;      // 0 = Start End, 1 = Finish End, 2 = Both Ends
    TubeCore::TubeCapDirection m_direction = TubeCore::TubeCapDirection::Outward;
    double m_thicknessMm = 3.0;
    double m_insetMm = 3.0;
    bool m_useRatio = true;
    double m_ratioOrOffset = 0.5;
    bool m_numericValid = true;
    QString m_lastError;
};

} // namespace TubeCAD::App
