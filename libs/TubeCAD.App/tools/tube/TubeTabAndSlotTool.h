// libs/TubeCAD.App/tools/tube/TubeTabAndSlotTool.h
// Standalone Tab & Slot tool (tube.tab_and_slot) reusing BooleanFeature (FeatureRegistry == 17 per D2).
#pragma once

#include "TubeToolSession.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/TubeCore/TabAndSlotAutoFrame.h>

#include <QString>
#include <QStringList>

#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::App {

class TubeTabAndSlotTool : public IInteractiveTool, public ITubeToolMetrics {
public:
    explicit TubeTabAndSlotTool(std::shared_ptr<TubeToolSession> session);
    ~TubeTabAndSlotTool() override = default;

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

    // D4: Prefill interactive card from an AI Co-Pilot tab_and_slot transaction (after clean undo).
    void prefillForTune(int plateBodyId, bool receiverIsTube, int receiverId,
                        int tabCount, double tabWidthMm, double tabDepthMm,
                        double clearanceMm, double endInsetMm);

private:
    struct ReceiverChoice {
        bool isTube = true;
        int id = -1; // tube memberId or PartDocument bodyId
        int featureId = -1;
        QString label;
    };

    void refreshChoices();
    void recomputePreview();
    int plateIndexForBodyId(int bodyId) const;
    int receiverIndex() const;
    TopoDS_Shape resolvePlateShape(int& outFeatureId) const;
    TopoDS_Shape resolveReceiverShape(ReceiverChoice& outChoice) const;

    std::shared_ptr<TubeToolSession> m_session;
    ToolContext m_ctx;

    std::vector<int> m_plateBodyIds;
    QStringList m_plateLabels;
    std::vector<ReceiverChoice> m_receivers;
    QStringList m_receiverLabels;

    int m_plateBodyId = -1;
    int m_receiverIdx = -1;
    int m_tabCount = 2;
    double m_tabWidthMm = 18.0;
    double m_tabDepthMm = 3.0;
    double m_clearanceMm = 0.10;
    double m_endInsetMm = 8.0;
    bool m_paramsValid = true;

    TubeCore::TabAndSlotMultiResult m_preview;
    QString m_lastError;
};

} // namespace TubeCAD::App
