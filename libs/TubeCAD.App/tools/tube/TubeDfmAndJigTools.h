// libs/TubeCAD.App/tools/tube/TubeDfmAndJigTools.h
// Layer 4 pure headless tools: WeldingJigTool and TubeDfmCheckTool (ZERO VTK / ZERO QtWidgets).
#pragma once

#include "TubeToolSession.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/TubeCore/TubeDfmClearance.h>
#include <TubeCAD/TubeCore/WeldingJigStlBuilder.h>

#include <QString>
#include <QStringList>

#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::App {

class WeldingJigTool : public IInteractiveTool, public ITubeToolMetrics {
public:
    explicit WeldingJigTool(std::shared_ptr<TubeToolSession> session);
    ~WeldingJigTool() override = default;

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
    double m_armLengthMm = 40.0;
    double m_wallThicknessMm = 8.0;
    double m_fdmClearanceMm = 0.30;
    double m_openSlotAngleDeg = 110.0;
    double m_meshDeflectionMm = 0.05;
    bool m_avoidAdjacentSolids = true;
    QString m_exportPath;

    bool m_armValid = true;
    bool m_wallValid = true;
    bool m_clearanceValid = true;
    bool m_slotAngleValid = true;
    bool m_deflectionValid = true;

    int m_pickStep = 0;
    TubeCore::WeldingJigResult m_previewJig;
    QString m_lastError;
};

class TubeDfmCheckTool : public IInteractiveTool, public ITubeToolMetrics {
public:
    explicit TubeDfmCheckTool(std::shared_ptr<TubeToolSession> session);
    ~TubeDfmCheckTool() override = default;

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

private:
    void refreshMemberChoices();
    void recomputeDfm();
    int memberIndexForId(int id) const;

    std::shared_ptr<TubeToolSession> m_session;
    ToolContext m_ctx;

    std::vector<int> m_memberIds;
    QStringList m_memberLabels;

    bool m_checkStlCollision = true;
    double m_sampleStepMm = 4.0;
    double m_tightThresholdMm = 5.0;
    bool m_checkTigTorch = true;
    int m_branchMemberId = -1;
    int m_headerMemberId = -1;

    bool m_stepValid = true;
    bool m_tightValid = true;
    int m_pickStep = 0;

    bool m_hasAnyShapes = false;
    bool m_hasStlScan = false;
    TubeCore::ClearanceMapReport m_stlReport;
    TubeCore::TigClearanceReport m_tigReport;
    std::vector<TubeDfmMarker> m_computedMarkers;

    std::vector<TubeDfmMarker> m_prevMarkers;
    QString m_prevDfmText;
    DiagnosticSeverity m_prevDfmSeverity = DiagnosticSeverity::Info;
    QString m_lastError;
};

} // namespace TubeCAD::App
