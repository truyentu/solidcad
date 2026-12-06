// libs/TubeCAD.App/tools/tube/TubeEndCapTool.cpp
#include "TubeEndCapTool.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>

#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace TubeCAD::App {

namespace {

const QStringList kEndChoices = {
    QStringLiteral("Start End"),
    QStringLiteral("Finish End"),
    QStringLiteral("Both Ends")
};

const QStringList kCapDirections = {
    QStringLiteral("Outward"),
    QStringLiteral("Inward"),
    QStringLiteral("Internal")
};

class CommitEndCapCommand : public QUndoCommand {
public:
    CommitEndCapCommand(
        QPointer<Model::PartDocument> doc,
        std::vector<std::unique_ptr<Model::IFeature>> features,
        std::shared_ptr<TubeToolSession> session,
        QString prevSummary,
        QString summary,
        const QString& text)
        : QUndoCommand(text)
        , m_doc(std::move(doc))
        , m_features(std::move(features))
        , m_session(std::move(session))
        , m_prevSummary(std::move(prevSummary))
        , m_summary(std::move(summary))
    {
    }

    void redo() override
    {
        if (m_doc) {
            if (!m_features.empty()) {
                m_featureIds.clear();
                for (auto& feat : m_features) {
                    m_featureIds.push_back(feat->id());
                    m_doc->addFeature(std::move(feat));
                }
                m_features.clear();
                m_doc->recompute();
            } else if (!m_detached.empty()) {
                for (auto it = m_detached.rbegin(); it != m_detached.rend(); ++it) {
                    if (it->feature) m_doc->restoreDetachedFeature(std::move(*it));
                }
                m_detached.clear();
            }
        }
        if (m_session) {
            m_session->lastFabSummary = m_summary;
            m_session->notifyAssemblyChanged();
        }
    }

    void undo() override
    {
        if (m_doc) {
            m_detached.clear();
            for (auto it = m_featureIds.rbegin(); it != m_featureIds.rend(); ++it) {
                auto rec = m_doc->detachFeatureForUndo(*it);
                if (rec.feature) m_detached.push_back(std::move(rec));
            }
        }
        if (m_session) {
            m_session->lastFabSummary = m_prevSummary;
            m_session->notifyAssemblyChanged();
        }
    }

private:
    QPointer<Model::PartDocument> m_doc;
    std::vector<std::unique_ptr<Model::IFeature>> m_features;
    std::vector<Model::DetachedFeatureRecord> m_detached;
    std::vector<int> m_featureIds;
    std::shared_ptr<TubeToolSession> m_session;
    QString m_prevSummary;
    QString m_summary;
};

} // namespace

TubeEndCapTool::TubeEndCapTool(std::shared_ptr<TubeToolSession> session)
    : m_session(std::move(session))
{
    refreshMemberChoices();
}

CommandDescriptor TubeEndCapTool::descriptor() const
{
    return {
        QStringLiteral("tube.end_cap"),
        QStringLiteral("End Cap"),
        WorkflowTab::TubeFrame,
        QStringLiteral("Fabricate"),
        QStringLiteral("end_cap"),
        QString(),
        QStringLiteral("Build laser-cuttable Outward, Inward, or Internal Tube End Cap plates (1:1 DXF ready)"),
        false
    };
}

void TubeEndCapTool::updateLiveCapPreview()
{
    if (!m_session) return;
    m_session->weldingJigPreviewShape = TopoDS_Shape();
    const auto* tube = m_session->assembly.member(m_sourceMemberId);
    if (tube && validate().valid) {
        std::vector<TubeCore::TubeEndSelect> ends = (m_endChoice == 0)
            ? std::vector<TubeCore::TubeEndSelect>{TubeCore::TubeEndSelect::StartEnd}
            : ((m_endChoice == 1)
                ? std::vector<TubeCore::TubeEndSelect>{TubeCore::TubeEndSelect::FinishEnd}
                : std::vector<TubeCore::TubeEndSelect>{TubeCore::TubeEndSelect::StartEnd, TubeCore::TubeEndSelect::FinishEnd});
        BRep_Builder builder;
        TopoDS_Compound comp;
        builder.MakeCompound(comp);
        int count = 0;
        for (auto whichEnd : ends) {
            TubeCore::TubeEndCapRequest req;
            req.endSelect = whichEnd;
            req.direction = m_direction;
            req.thicknessMm = m_thicknessMm;
            req.insetDistanceMm = m_insetMm;
            req.useThicknessRatio = m_useRatio;
            req.thicknessRatio = m_ratioOrOffset;
            req.explicitOffsetMm = m_ratioOrOffset;
            const auto res = TubeCore::TubeEndCapBuilder::buildEndCap(*tube, req);
            if (res.success && !res.capShape.IsNull()) { builder.Add(comp, res.capShape); ++count; }
        }
        if (count > 0) m_session->weldingJigPreviewShape = comp;
    }
    m_session->notifyDfmVisualsChanged();
}

void TubeEndCapTool::refreshMemberChoices()
{
    m_memberIds.clear();
    m_memberLabels.clear();
    if (!m_session) return;
    for (const auto& m : m_session->assembly.members()) {
        m_memberIds.push_back(m.id);
        m_memberLabels.append(m_session->formatMemberChoiceLabel(m));
    }
    if (m_memberIds.empty()) m_sourceMemberId = -1;
    else if (!m_session->assembly.member(m_sourceMemberId)) m_sourceMemberId = m_memberIds.back();
}

int TubeEndCapTool::memberIndexForId(int id) const
{
    for (size_t i = 0; i < m_memberIds.size(); ++i) {
        if (m_memberIds[i] == id) return static_cast<int>(i);
    }
    return 0;
}

PropertySchema TubeEndCapTool::propertySchema() const
{
    PropertySchema s;
    const QStringList labels = m_memberLabels.isEmpty() ? QStringList{QStringLiteral("(No tubes in assembly)")} : m_memberLabels;
    s.addField(SegmentedToggleField{QStringLiteral("sourceMemberId"), QStringLiteral("Target Tube"), labels, memberIndexForId(m_sourceMemberId)});
    s.addField(SegmentedToggleField{QStringLiteral("endChoice"), QStringLiteral("Tube End"), kEndChoices, m_endChoice});
    s.addField(SegmentedToggleField{QStringLiteral("direction"), QStringLiteral("Cap Position"), kCapDirections, static_cast<int>(m_direction)});
    s.addField(NumericExprField{QStringLiteral("thicknessMm"), QStringLiteral("Cap Thickness"), QStringLiteral("mm"), 0.5, 25.0, 0.5, m_thicknessMm});
    // Stage B-4 (B4-03): Hide Internal Inset when cap position is Outward or Inward
    if (m_direction == TubeCore::TubeCapDirection::Internal) {
        s.addField(NumericExprField{QStringLiteral("insetMm"), QStringLiteral("Internal Inset"), QStringLiteral("mm"), 0.0, 100.0, 1.0, m_insetMm});
    }
    s.addField(CheckboxField{QStringLiteral("useRatio"), QStringLiteral("Use Wall Thickness Ratio"), m_useRatio});
    s.addField(NumericExprField{QStringLiteral("ratioOrOffset"),
        m_useRatio ? QStringLiteral("Wall Ratio (0..0.9)") : QStringLiteral("TIG Setback (mm)"),
        m_useRatio ? QString() : QStringLiteral("mm"), 0.0, 15.0, 0.1, m_ratioOrOffset});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("End Cap"), liveMetricSeverity(), liveMetricText()});
    return s;
}

void TubeEndCapTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_lastError.clear();
    refreshMemberChoices();
    // Stage B-4 (B4-03): Auto-detect open (un-notched / unjoined) tube end on activation
    if (m_session) {
        if (const auto* tube = m_session->assembly.member(m_sourceMemberId)) {
            m_endChoice = (TubeCore::TubeEndCapBuilder::detectBestOpenEnd(*tube, m_session->assembly) == TubeCore::TubeEndSelect::FinishEnd) ? 1 : 0;
        }
    }
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(m_memberIds.empty()
            ? QStringLiteral("Create a tube member first before adding End Caps")
            : QStringLiteral("End Cap: click a tube end in viewport (auto-detects open end), choose Outward / Inward / Internal, press OK."));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    updateLiveCapPreview();
}

void TubeEndCapTool::onEntityPicked(const PickHit& hit)
{
    if (!m_session || hit.entityId <= 0) return;
    const auto* tube = m_session->assembly.member(hit.entityId);
    if (!tube) return;
    m_lastError.clear();
    m_sourceMemberId = hit.entityId;
    const Eigen::Vector3d clickPt(hit.worldX, hit.worldY, hit.worldZ);
    const bool hasClick = clickPt.allFinite() && clickPt.norm() > 1e-6;
    const auto best = TubeCore::TubeEndCapBuilder::detectBestOpenEnd(
        *tube, m_session->assembly, hasClick ? &clickPt : nullptr);
    m_endChoice = (best == TubeCore::TubeEndSelect::FinishEnd) ? 1 : 0;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    updateLiveCapPreview();
}

void TubeEndCapTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    m_lastError.clear();
    bool ok = true;
    if (key == QLatin1String("sourceMemberId")) {
        if (int id = m_session ? m_session->resolveMemberIdFromChoice(value, m_memberIds) : -1; id > 0) m_sourceMemberId = id;
    } else if (key == QLatin1String("endChoice")) {
        if (int idx = TubeToolSession::parseChoiceIndex(value, kEndChoices); idx >= 0) m_endChoice = idx;
    } else if (key == QLatin1String("direction")) {
        if (int idx = TubeToolSession::parseChoiceIndex(value, kCapDirections); idx >= 0) {
            m_direction = static_cast<TubeCore::TubeCapDirection>(std::clamp(idx, 0, 2));
            if (m_direction == TubeCore::TubeCapDirection::Internal && m_useRatio && m_ratioOrOffset > 0.2) {
                m_ratioOrOffset = 0.05; // Tight slip-fit inside ID bore
            }
        }
    } else if (key == QLatin1String("thicknessMm")) {
        m_thicknessMm = TubeToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
    } else if (key == QLatin1String("insetMm")) {
        m_insetMm = TubeToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
    } else if (key == QLatin1String("useRatio")) {
        m_useRatio = TubeToolSession::parseBool(value, m_useRatio);
    } else if (key == QLatin1String("ratioOrOffset")) {
        m_ratioOrOffset = TubeToolSession::parseNumeric(value, m_useRatio ? QString() : QStringLiteral("mm"), ok);
    }
    m_numericValid = ok;
    updateLiveCapPreview();
}

ValidationSummary TubeEndCapTool::validate() const
{
    if (!m_session || !m_session->partDocument) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_DOC"), QStringLiteral("Active PartDocument required."));
    }
    if (!m_session->assembly.member(m_sourceMemberId)) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_TUBE"), QStringLiteral("Add and select a tube member first."));
    }
    if (!m_numericValid || m_thicknessMm <= 0.2 || m_insetMm < 0.0 || m_ratioOrOffset < 0.0) {
        return ValidationSummary::error(QStringLiteral("ERR_INVALID_CAP"), QStringLiteral("Check cap thickness, inset, and weld setback."));
    }
    return ValidationSummary::ok();
}

bool TubeEndCapTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> TubeEndCapTool::commit()
{
    if (!isReadyToPreview() || !m_session || !m_session->partDocument) return nullptr;
    const auto* tube = m_session->assembly.member(m_sourceMemberId);
    if (!tube) return nullptr;

    std::vector<TubeCore::TubeEndSelect> ends;
    if (m_endChoice == 0) ends = {TubeCore::TubeEndSelect::StartEnd};
    else if (m_endChoice == 1) ends = {TubeCore::TubeEndSelect::FinishEnd};
    else ends = {TubeCore::TubeEndSelect::StartEnd, TubeCore::TubeEndSelect::FinishEnd};

    std::vector<std::unique_ptr<Model::IFeature>> created;
    double lastDia = 0.0;
    for (auto whichEnd : ends) {
        TubeCore::TubeEndCapRequest req;
        req.endSelect = whichEnd;
        req.direction = m_direction;
        req.thicknessMm = m_thicknessMm;
        req.insetDistanceMm = m_insetMm;
        req.useThicknessRatio = m_useRatio;
        req.thicknessRatio = m_ratioOrOffset;
        req.explicitOffsetMm = m_ratioOrOffset;

        const auto res = TubeCore::TubeEndCapBuilder::buildEndCap(*tube, req);
        if (!res.success || res.capShape.IsNull()) {
            m_lastError = res.message.isEmpty() ? res.errorCode : res.message;
            if (m_ctx.setValidationSummary) {
                m_ctx.setValidationSummary(ValidationSummary::error(res.errorCode, m_lastError));
            }
            return nullptr;
        }
        lastDia = res.capDiameterMm;
        auto feat = std::make_unique<Model::ImportedBodyFeature>(m_session->partDocument->nextObjectId());
        feat->setName(QStringLiteral("EndCap_T%1_%2")
            .arg(tube->id)
            .arg(whichEnd == TubeCore::TubeEndSelect::StartEnd ? QStringLiteral("Start") : QStringLiteral("End")));
        feat->setImportedShape(res.capShape);
        created.push_back(std::move(feat));
    }

    m_session->weldingJigPreviewShape = TopoDS_Shape();
    m_session->notifyDfmVisualsChanged();
    const QString summary = QStringLiteral("End Cap Ø%1 × %2 mm (%3) added to Part Bodies (DXF 1:1 ready)")
        .arg(lastDia, 0, 'f', 1).arg(m_thicknessMm, 0, 'f', 1).arg(kCapDirections.value(static_cast<int>(m_direction)));
    return std::make_unique<CommitEndCapCommand>(
        m_session->partDocument, std::move(created), m_session, m_session->lastFabSummary, summary, summary);
}

void TubeEndCapTool::onCancel()
{
    if (m_session) {
        m_session->weldingJigPreviewShape = TopoDS_Shape();
        m_session->notifyDfmVisualsChanged();
    }
}

QString TubeEndCapTool::liveMetricText() const
{
    if (!m_lastError.isEmpty()) return m_lastError;
    const auto* tube = m_session ? m_session->assembly.member(m_sourceMemberId) : nullptr;
    if (!tube) return QStringLiteral("No tube selected");
    TubeCore::TubeEndCapRequest req;
    req.direction = m_direction;
    req.thicknessMm = m_thicknessMm;
    req.insetDistanceMm = m_insetMm;
    req.useThicknessRatio = m_useRatio;
    req.thicknessRatio = m_ratioOrOffset;
    req.explicitOffsetMm = m_ratioOrOffset;
    const auto preview = TubeCore::TubeEndCapBuilder::buildEndCap(*tube, req);
    if (!preview.success) return preview.message;
    return QStringLiteral("%1 | Cap Ø%2 × %3 mm (DXF Ready)")
        .arg(kCapDirections.value(static_cast<int>(m_direction)))
        .arg(preview.capDiameterMm, 0, 'f', 2)
        .arg(m_thicknessMm, 0, 'f', 1);
}

DiagnosticSeverity TubeEndCapTool::liveMetricSeverity() const
{
    return (m_lastError.isEmpty() && validate().valid) ? DiagnosticSeverity::Info : DiagnosticSeverity::Warning;
}

std::vector<std::pair<QString, PropertyValue>> TubeEndCapTool::syncedCardProperties() const
{
    return {{QStringLiteral("sourceMemberId"), memberIndexForId(m_sourceMemberId)},
            {QStringLiteral("endChoice"), m_endChoice}};
}

bool TubeEndCapTool::buildGhostPreview(TubeGhostPreviewData& out) const
{
    if (!m_session || m_session->weldingJigPreviewShape.IsNull()) return false;
    out.primaryCyanShapes.push_back(m_session->weldingJigPreviewShape);
    return true;
}

void TubeEndCapTool::refreshFromAssembly()
{
    m_lastError.clear();
    refreshMemberChoices();
}

} // namespace TubeCAD::App
