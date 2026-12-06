// libs/TubeCAD.App/tools/tube/CutWeldTubeTool.h
// Structural Cut-Weld Tube Member tool: Round CHS, Square SHS, Rect RHS & Sketch Chain Miter/Butt (DEC-SC-004).
#pragma once

#include "TubeToolSession.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeSectionProfileBuilder.h>

#include <Eigen/Core>
#include <QString>

#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::App {

class CutWeldTubeTool : public IInteractiveTool, public ITubeToolMetrics {
public:
    explicit CutWeldTubeTool(std::shared_ptr<TubeToolSession> session);
    ~CutWeldTubeTool() override = default;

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

    // Stage B-4 lifecycle & 1-click bridge helpers
    void enterEditMode(int memberId, const TubeCore::CutWeldMemberSpec& existingSpec);
    bool isEditMode() const noexcept { return m_editingMemberId > 0; }
    int editingMemberId() const noexcept { return m_editingMemberId; }

    void prefillFromCylinder(const Eigen::Vector3d& startWorld,
                             const Eigen::Vector3d& endWorld,
                             double outerDiameterMm,
                             double wallThicknessMm = 2.5);

    void setSketchChainSegments(int sketchId,
                                std::vector<TubeCore::StructuralSegmentInput> segments);
    bool isSketchChainMode() const noexcept { return m_inputMode == 1; }

private:
    TubeCore::CutWeldMemberSpec buildSpec() const;
    void autoPopulateSketchChainIfEmpty();
    void resetEditState();

    std::shared_ptr<TubeToolSession> m_session;
    ToolContext m_ctx;

    TubeCore::TubeRole m_role = TubeCore::TubeRole::CrossBar;
    int m_inputMode = 0; // 0 = Pick Points, 1 = Sketch Chain
    TubeCore::StructuralCornerMode m_cornerMode = TubeCore::StructuralCornerMode::Miter;
    TubeCore::TubeSectionProfile m_sectionProfile = TubeCore::TubeSectionProfile::RoundChs;
    double m_odMm = 38.0;
    double m_sectionWidthMm = 40.0;
    double m_sectionHeightMm = 40.0;
    double m_wallMm = 2.5;
    double m_cornerRadiusMm = 0.0;
    TubeCore::ProfileAlignment m_alignment = TubeCore::ProfileAlignment::Center;
    double m_rotationDeg = 0.0;
    Eigen::Vector3d m_refUpHint = Eigen::Vector3d::UnitZ();

    Eigen::Vector3d m_startPoint = Eigen::Vector3d(-400.0, 0.0, 300.0);
    Eigen::Vector3d m_endPoint = Eigen::Vector3d(400.0, 0.0, 300.0);
    bool m_odValid = true;
    bool m_wallValid = true;
    bool m_coordsValid = true;
    int m_pickCount = 0;

    int m_editingMemberId = -1;
    QString m_editingName;
    int m_chainSketchId = -1;
    std::vector<TubeCore::StructuralSegmentInput> m_chainSegments;
};

} // namespace TubeCAD::App
