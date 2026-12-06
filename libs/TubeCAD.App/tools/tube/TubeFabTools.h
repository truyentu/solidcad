// libs/TubeCAD.App/tools/tube/TubeFabTools.h
// Layer 4 pure headless CornerGussetTool (+ Tab & Slot on Tube A/B/Both, Nose Chamfer & Live Ghost).
#pragma once

#include "MirrorTubeTool.h"
#include "TubeToolSession.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/TubeCore/CornerGussetAndTabSlot.h>

#include <QString>
#include <QStringList>

#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::App {

class CornerGussetTool : public IInteractiveTool, public ITubeToolMetrics {
public:
    explicit CornerGussetTool(std::shared_ptr<TubeToolSession> session);
    ~CornerGussetTool() override = default;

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

    // D4: Prefill interactive card from an AI Co-Pilot corner_gusset transaction (after clean undo).
    void prefillForTune(int tubeAId, int tubeBId, double legLengthMm, double thicknessMm,
                        double weldGapMm, double lighteningHoleDiaMm, double chamferNoseMm,
                        bool addTabAndSlot, int tabTargetMode, double tabWidthMm,
                        double tabClearanceMm, bool flipLegA, bool flipLegB);

private:
    void refreshMemberChoices();
    void recomputePreview();
    int memberIndexForId(int id) const;

    std::shared_ptr<TubeToolSession> m_session;
    ToolContext m_ctx;

    std::vector<int> m_memberIds;
    QStringList m_memberLabels;

    int m_tubeAId = -1;
    int m_tubeBId = -1;
    double m_legLengthMm = 80.0;
    double m_thicknessMm = 4.0;
    double m_weldGapMm = 1.0;
    double m_lighteningHoleDiaMm = 20.0;
    double m_chamferNoseMm = 0.0;
    bool m_addTabAndSlot = false;
    int m_tabTargetMode = 0; // 0=Tube A, 1=Tube B, 2=Both (A & B)
    double m_tabWidthMm = 20.0;
    double m_tabClearanceMm = 0.10;
    bool m_flipLegA = false;
    bool m_flipLegB = false;

    bool m_legValid = true;
    bool m_thickValid = true;
    bool m_gapValid = true;
    bool m_holeValid = true;
    bool m_chamferValid = true;
    bool m_tabWidthValid = true;
    bool m_tabClearValid = true;

    int m_pickStep = 0;
    bool m_junctionFound = false;
    double m_previewAngleDeg = 0.0;
    QString m_lastError;
};

} // namespace TubeCAD::App
