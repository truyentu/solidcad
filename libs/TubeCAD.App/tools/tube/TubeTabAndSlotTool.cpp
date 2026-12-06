// libs/TubeCAD.App/tools/tube/TubeTabAndSlotTool.cpp
#include "TubeTabAndSlotTool.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/BooleanFeature.h>

#include <BRepBuilderAPI_Copy.hxx>
#include <Standard_Failure.hxx>

#include <algorithm>
#include <cmath>
#include <utility>

namespace TubeCAD::App {

namespace {

TopoDS_Shape copyShapeSafe(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return TopoDS_Shape();
    try {
        BRepBuilderAPI_Copy cp(shape, Standard_True);
        return (cp.IsDone() && !cp.Shape().IsNull()) ? cp.Shape() : TopoDS_Shape();
    } catch (const Standard_Failure&) { return TopoDS_Shape(); }
}

class CommitTabAndSlotCommand : public QUndoCommand {
public:
    CommitTabAndSlotCommand(
        QPointer<Model::PartDocument> doc,
        std::vector<std::unique_ptr<Model::IFeature>> addedFeatures,
        std::shared_ptr<TubeToolSession> session,
        int targetTubeId,
        bool prevHasNotch,
        TopoDS_Shape prevTubeNotch,
        TopoDS_Shape slottedTube,
        TopoDS_Shape slotToolShape,
        QString prevSummary,
        QString summary,
        const QString& text)
        : QUndoCommand(text)
        , m_doc(std::move(doc))
        , m_features(std::move(addedFeatures))
        , m_session(std::move(session))
        , m_targetTubeId(targetTubeId)
        , m_prevHasNotch(prevHasNotch)
        , m_prevTubeNotch(std::move(prevTubeNotch))
        , m_slottedTube(std::move(slottedTube))
        , m_slotToolShape(std::move(slotToolShape))
        , m_prevSummary(std::move(prevSummary))
        , m_summary(std::move(summary))
    {}

    void redo() override
    {
        if (m_doc) {
            if (!m_features.empty()) {
                m_featureIds.clear();
                for (auto& f : m_features) {
                    m_featureIds.push_back(f->id());
                    m_doc->addFeature(std::move(f));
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
            if (m_targetTubeId > 0 && !m_slottedTube.IsNull()) {
                m_prevSlotCuts = m_session->assembly.slotCuts();
                if (!m_slotToolShape.IsNull()) {
                    TubeCore::TubeSlotCutSpec sc;
                    sc.targetMemberId = m_targetTubeId;
                    sc.label = m_summary;
                    sc.slotToolShape = m_slotToolShape;
                    sc.valid = true;
                    m_session->assembly.addSlotCut(sc);
                }
                m_session->assembly.setNotchedShape(m_targetTubeId, m_slottedTube);
            }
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
            if (m_targetTubeId > 0) {
                m_session->assembly.setSlotCuts(m_prevSlotCuts);
                if (m_prevHasNotch && !m_prevTubeNotch.IsNull()) {
                    m_session->assembly.setNotchedShape(m_targetTubeId, m_prevTubeNotch);
                } else {
                    m_session->assembly.clearNotch(m_targetTubeId);
                }
            }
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
    int m_targetTubeId = -1;
    bool m_prevHasNotch = false;
    TopoDS_Shape m_prevTubeNotch;
    TopoDS_Shape m_slottedTube;
    TopoDS_Shape m_slotToolShape;
    std::vector<TubeCore::TubeSlotCutSpec> m_prevSlotCuts;
    QString m_prevSummary;
    QString m_summary;
};

} // namespace

TubeTabAndSlotTool::TubeTabAndSlotTool(std::shared_ptr<TubeToolSession> session)
    : m_session(std::move(session))
{
    refreshChoices();
    recomputePreview();
}

CommandDescriptor TubeTabAndSlotTool::descriptor() const
{
    return {
        QStringLiteral("tube.tab_and_slot"),
        QStringLiteral("Tab & Slot"),
        WorkflowTab::TubeFrame,
        QStringLiteral("Fabricate"),
        QStringLiteral("tab_slot"),
        QString(),
        QStringLiteral("Auto-place interlocking tabs on a plate and matching clearance slots on a tube or second plate"),
        false
    };
}

void TubeTabAndSlotTool::refreshChoices()
{
    m_plateBodyIds.clear();
    m_plateLabels.clear();
    m_receivers.clear();
    m_receiverLabels.clear();
    if (!m_session) return;

    if (m_session->partDocument) {
        for (const auto& b : m_session->partDocument->bodyRegistry().activeBodies()) {
            if (b.shape.IsNull()) continue;
            m_plateBodyIds.push_back(b.bodyId);
            m_plateLabels.append(QStringLiteral("%1 (#%2)").arg(b.name).arg(b.bodyId));
        }
    }
    for (const auto& m : m_session->assembly.members()) {
        if (m.activeShape().IsNull()) continue;
        const QString lbl = QStringLiteral("Tube: %1").arg(m_session->formatMemberChoiceLabel(m));
        m_receivers.push_back({true, m.id, -1, lbl});
        m_receiverLabels.append(lbl);
    }
    if (m_session->partDocument) {
        for (const auto& b : m_session->partDocument->bodyRegistry().activeBodies()) {
            if (b.shape.IsNull()) continue;
            const QString lbl = QStringLiteral("Solid: %1 (#%2)").arg(b.name).arg(b.bodyId);
            m_receivers.push_back({false, b.bodyId, b.lastFeatureId, lbl});
            m_receiverLabels.append(lbl);
        }
    }

    if (m_plateBodyIds.empty()) {
        m_plateBodyId = -1;
    } else if (plateIndexForBodyId(m_plateBodyId) < 0) {
        m_plateBodyId = m_plateBodyIds.back();
    }

    if (m_receivers.empty()) {
        m_receiverIdx = -1;
    } else if (m_receiverIdx < 0 || m_receiverIdx >= static_cast<int>(m_receivers.size()) ||
               (!m_receivers[static_cast<std::size_t>(m_receiverIdx)].isTube &&
                m_receivers[static_cast<std::size_t>(m_receiverIdx)].id == m_plateBodyId)) {
        m_receiverIdx = 0;
        for (std::size_t i = 0; i < m_receivers.size(); ++i) {
            if (m_receivers[i].isTube || m_receivers[i].id != m_plateBodyId) {
                m_receiverIdx = static_cast<int>(i);
                break;
            }
        }
    }
}

int TubeTabAndSlotTool::plateIndexForBodyId(int bodyId) const
{
    for (std::size_t i = 0; i < m_plateBodyIds.size(); ++i) {
        if (m_plateBodyIds[i] == bodyId) return static_cast<int>(i);
    }
    return -1;
}

int TubeTabAndSlotTool::receiverIndex() const
{
    return (m_receiverIdx >= 0 && m_receiverIdx < static_cast<int>(m_receivers.size())) ? m_receiverIdx : 0;
}

TopoDS_Shape TubeTabAndSlotTool::resolvePlateShape(int& outFeatureId) const
{
    outFeatureId = -1;
    if (!m_session || !m_session->partDocument) return TopoDS_Shape();
    for (const auto& b : m_session->partDocument->bodyRegistry().activeBodies()) {
        if (b.bodyId == m_plateBodyId) {
            outFeatureId = b.lastFeatureId;
            return b.shape;
        }
    }
    return TopoDS_Shape();
}

TopoDS_Shape TubeTabAndSlotTool::resolveReceiverShape(ReceiverChoice& outChoice) const
{
    outChoice = {};
    if (!m_session || m_receiverIdx < 0 || m_receiverIdx >= static_cast<int>(m_receivers.size())) return TopoDS_Shape();
    outChoice = m_receivers[static_cast<std::size_t>(m_receiverIdx)];
    if (outChoice.isTube) {
        if (const auto* m = m_session->assembly.member(outChoice.id)) return m->activeShape();
        return TopoDS_Shape();
    }
    if (m_session->partDocument) {
        for (const auto& b : m_session->partDocument->bodyRegistry().activeBodies()) {
            if (b.bodyId == outChoice.id) { outChoice.featureId = b.lastFeatureId; return b.shape; }
        }
    }
    return TopoDS_Shape();
}

PropertySchema TubeTabAndSlotTool::propertySchema() const
{
    PropertySchema s;
    const QString mm = QStringLiteral("mm");
    const QStringList pLbls = m_plateLabels.isEmpty() ? QStringList{QStringLiteral("(No solid plate body)")} : m_plateLabels;
    const QStringList rLbls = m_receiverLabels.isEmpty() ? QStringList{QStringLiteral("(No tube or receiver body)")} : m_receiverLabels;
    s.addField(SegmentedToggleField{QStringLiteral("plateBodyId"), QStringLiteral("Tab Plate"), pLbls, std::max(0, plateIndexForBodyId(m_plateBodyId))});
    s.addField(SegmentedToggleField{QStringLiteral("receiverIdx"), QStringLiteral("Slot Receiver"), rLbls, receiverIndex()});
    s.addField(NumericExprField{QStringLiteral("tabCount"), QStringLiteral("Tab Count"), QString(), 1.0, 6.0, 1.0, static_cast<double>(m_tabCount)});
    s.addField(NumericExprField{QStringLiteral("tabWidthMm"), QStringLiteral("Tab Width"), mm, 4.0, 120.0, 2.0, m_tabWidthMm});
    s.addField(NumericExprField{QStringLiteral("tabDepthMm"), QStringLiteral("Tab Length"), mm, 1.0, 30.0, 0.5, m_tabDepthMm});
    s.addField(NumericExprField{QStringLiteral("clearanceMm"), QStringLiteral("Clearance"), mm, 0.0, 0.5, 0.05, m_clearanceMm});
    s.addField(NumericExprField{QStringLiteral("endInsetMm"), QStringLiteral("End Inset"), mm, 0.0, 100.0, 2.0, m_endInsetMm});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QString(), liveMetricSeverity(), liveMetricText()});
    return s;
}

void TubeTabAndSlotTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_lastError.clear();
    refreshChoices();
    recomputePreview();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Tab & Slot: pick Tab Plate and Slot Receiver (Tube or Solid), adjust tabs, then press OK"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void TubeTabAndSlotTool::onEntityPicked(const PickHit& hit)
{
    if (!m_session || hit.entityId <= 0) return;
    // Clicking a tube sets it as Slot Receiver automatically
    for (std::size_t i = 0; i < m_receivers.size(); ++i) {
        if (m_receivers[i].isTube && m_receivers[i].id == hit.entityId) {
            m_receiverIdx = static_cast<int>(i);
            m_lastError.clear();
            recomputePreview();
            if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
            return;
        }
    }
}

void TubeTabAndSlotTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    m_lastError.clear();
    bool ok = true;
    const QString mm = QStringLiteral("mm");
    if (key == QLatin1String("plateBodyId")) {
        if (const int idx = TubeToolSession::parseChoiceIndex(value, m_plateLabels); idx >= 0 && idx < static_cast<int>(m_plateBodyIds.size())) {
            m_plateBodyId = m_plateBodyIds[static_cast<std::size_t>(idx)];
        }
    } else if (key == QLatin1String("receiverIdx")) {
        if (const int idx = TubeToolSession::parseChoiceIndex(value, m_receiverLabels); idx >= 0 && idx < static_cast<int>(m_receivers.size())) {
            m_receiverIdx = idx;
        }
    } else if (key == QLatin1String("tabCount")) {
        const double v = TubeToolSession::parseNumeric(value, QString(), ok);
        if (ok) m_tabCount = std::clamp(static_cast<int>(std::llround(v)), 1, 6);
    } else if (key == QLatin1String("tabWidthMm")) {
        const double v = TubeToolSession::parseNumeric(value, mm, ok);
        if (ok) m_tabWidthMm = v;
    } else if (key == QLatin1String("tabDepthMm")) {
        const double v = TubeToolSession::parseNumeric(value, mm, ok);
        if (ok) m_tabDepthMm = v;
    } else if (key == QLatin1String("clearanceMm")) {
        const double v = TubeToolSession::parseNumeric(value, mm, ok);
        if (ok) m_clearanceMm = v;
    } else if (key == QLatin1String("endInsetMm")) {
        const double v = TubeToolSession::parseNumeric(value, mm, ok);
        if (ok) m_endInsetMm = v;
    }
    m_paramsValid = ok && m_tabCount >= 1 && m_tabCount <= 6 &&
                    m_tabWidthMm >= 4.0 && m_tabDepthMm >= 1.0 &&
                    m_clearanceMm >= 0.0 && m_clearanceMm <= 0.5 && m_endInsetMm >= 0.0;
    recomputePreview();
}

void TubeTabAndSlotTool::recomputePreview()
{
    m_preview = {};
    int plateFeatId = -1;
    const TopoDS_Shape plate = resolvePlateShape(plateFeatId);
    ReceiverChoice rc;
    const TopoDS_Shape recv = resolveReceiverShape(rc);
    if (plate.IsNull() || recv.IsNull() || !m_paramsValid) return;
    if (!rc.isTube && rc.id == m_plateBodyId) return;

    TubeCore::TabAndSlotAutoSpec spec;
    spec.tabCount = m_tabCount;
    spec.tabWidthMm = m_tabWidthMm;
    spec.tabDepthMm = m_tabDepthMm;
    spec.fitClearanceMm = m_clearanceMm;
    spec.endInsetMm = m_endInsetMm;
    m_preview = TubeCore::TabAndSlotAutoFrame::buildAutoTabAndSlots(plate, recv, spec);
}

ValidationSummary TubeTabAndSlotTool::validate() const
{
    if (!m_session || !m_session->partDocument) return ValidationSummary::error(QStringLiteral("ERR_NO_DOC"), QStringLiteral("Active PartDocument required."));
    if (m_plateBodyIds.empty()) return ValidationSummary::error(QStringLiteral("ERR_NO_PLATE"), QStringLiteral("Create a flat bracket/plate solid body first."));
    if (m_receivers.empty() || m_receiverIdx < 0) return ValidationSummary::error(QStringLiteral("ERR_NO_RECEIVER"), QStringLiteral("Need a Tube or second Solid Body as Slot Receiver."));
    const auto& rc = m_receivers[static_cast<std::size_t>(m_receiverIdx)];
    if (!rc.isTube && rc.id == m_plateBodyId) return ValidationSummary::error(QStringLiteral("ERR_SAME_BODY"), QStringLiteral("Tab Plate and Slot Receiver must be two distinct bodies."));
    if (!m_paramsValid) return ValidationSummary::error(QStringLiteral("ERR_INVALID_PARAMS"), QStringLiteral("Check Tab Count (1..6), Width, Length, and Clearance (0..0.5 mm)."));
    if (!m_preview.success) return ValidationSummary::error(m_preview.errorCode.isEmpty() ? QStringLiteral("ERR_TAB_SLOT_FAILED") : m_preview.errorCode,
                                                            m_preview.message.isEmpty() ? QStringLiteral("Plate and Receiver do not form a valid Tab & Slot contact.") : m_preview.message);
    return ValidationSummary::ok();
}

bool TubeTabAndSlotTool::isReadyToPreview() const { return validate().valid; }

bool TubeTabAndSlotTool::buildGhostPreview(TubeGhostPreviewData& out) const
{
    if (!m_preview.success) return false;
    if (!m_preview.combinedTabToolShape.IsNull()) out.primaryCyanShapes.push_back(m_preview.combinedTabToolShape);
    if (!m_preview.combinedSlotToolShape.IsNull()) out.removedRedShapes.push_back(m_preview.combinedSlotToolShape);
    return !out.primaryCyanShapes.empty() || !out.removedRedShapes.empty();
}

std::unique_ptr<QUndoCommand> TubeTabAndSlotTool::commit()
{
    if (!isReadyToPreview() || !m_session || !m_session->partDocument) return nullptr;
    int plateFeatId = -1;
    const TopoDS_Shape plateShape = resolvePlateShape(plateFeatId);
    ReceiverChoice rc;
    const TopoDS_Shape recvShape = resolveReceiverShape(rc);
    if (plateShape.IsNull() || recvShape.IsNull() || plateFeatId < 0) return nullptr;

    auto* plateFeat = m_session->partDocument->feature(plateFeatId);
    if (!plateFeat) return nullptr;

    // D2: Reuse parametric BooleanFeature(externalToolShapes) so FeatureRegistry stays == 17!
    std::vector<std::unique_ptr<Model::IFeature>> added;
    auto tabFeat = std::make_unique<Model::BooleanFeature>(m_session->partDocument->nextObjectId());
    tabFeat->setName(QStringLiteral("TabAndSlot_Tabs_%1").arg(m_plateBodyId));
    tabFeat->setBooleanType(Model::BooleanType::Union);
    tabFeat->setFirstShape(plateFeat);
    tabFeat->setExternalToolShapes({copyShapeSafe(m_preview.combinedTabToolShape)}, {}, {QStringLiteral("Tabs")});
    if (!tabFeat->recompute()) {
        m_lastError = tabFeat->errorMessage();
        return nullptr;
    }
    added.push_back(std::move(tabFeat));

    int targetTubeId = -1;
    bool prevHasNotch = false;
    TopoDS_Shape prevNotch, slottedTube;

    if (rc.isTube) {
        targetTubeId = rc.id;
        if (const auto* tube = m_session->assembly.member(rc.id)) {
            prevHasNotch = tube->hasNotch;
            prevNotch = prevHasNotch ? copyShapeSafe(tube->notchedShape) : TopoDS_Shape();
            slottedTube = copyShapeSafe(m_preview.previewSlottedReceiver);
        }
    } else if (auto* recvFeat = m_session->partDocument->feature(rc.featureId)) {
        auto slotFeat = std::make_unique<Model::BooleanFeature>(m_session->partDocument->nextObjectId());
        slotFeat->setName(QStringLiteral("TabAndSlot_Slots_%1").arg(rc.id));
        slotFeat->setBooleanType(Model::BooleanType::Cut);
        slotFeat->setFirstShape(recvFeat);
        slotFeat->setExternalToolShapes({copyShapeSafe(m_preview.combinedSlotToolShape)}, {}, {QStringLiteral("Slots")});
        if (!slotFeat->recompute()) {
            m_lastError = slotFeat->errorMessage();
            return nullptr;
        }
        added.push_back(std::move(slotFeat));
    }

    const QString summary = m_preview.message;
    return std::make_unique<CommitTabAndSlotCommand>(
        m_session->partDocument, std::move(added), m_session, targetTubeId,
        prevHasNotch, prevNotch, slottedTube, copyShapeSafe(m_preview.combinedSlotToolShape),
        m_session->lastFabSummary, summary, summary);
}

void TubeTabAndSlotTool::onCancel() {}

QString TubeTabAndSlotTool::liveMetricText() const
{
    if (!m_lastError.isEmpty()) return m_lastError;
    const ValidationSummary v = validate();
    if (!v.valid && !v.diagnostics.empty()) return v.diagnostics.front().message;
    return m_preview.message;
}

DiagnosticSeverity TubeTabAndSlotTool::liveMetricSeverity() const
{
    return (m_lastError.isEmpty() && validate().valid) ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

std::vector<std::pair<QString, PropertyValue>> TubeTabAndSlotTool::syncedCardProperties() const
{
    return {{QStringLiteral("plateBodyId"), std::max(0, plateIndexForBodyId(m_plateBodyId))},
            {QStringLiteral("receiverIdx"), receiverIndex()}};
}

void TubeTabAndSlotTool::refreshFromAssembly()
{
    m_lastError.clear();
    refreshChoices();
    recomputePreview();
}

void TubeTabAndSlotTool::prefillForTune(
    int plateBodyId, bool receiverIsTube, int receiverId,
    int tabCount, double tabWidthMm, double tabDepthMm,
    double clearanceMm, double endInsetMm)
{
    m_lastError.clear();
    refreshChoices();
    if (plateBodyId > 0) {
        if (plateIndexForBodyId(plateBodyId) >= 0) {
            m_plateBodyId = plateBodyId;
        } else if (m_session && m_session->partDocument) {
            for (const auto& b : m_session->partDocument->bodyRegistry().activeBodies()) {
                if (b.lastFeatureId == plateBodyId || b.sourceFeatureId == plateBodyId) {
                    m_plateBodyId = b.bodyId;
                    break;
                }
            }
        }
    }
    if (receiverId > 0) {
        for (std::size_t i = 0; i < m_receivers.size(); ++i) {
            const auto& rc = m_receivers[i];
            if (rc.isTube == receiverIsTube && (rc.id == receiverId || (!receiverIsTube && rc.featureId == receiverId))) {
                m_receiverIdx = static_cast<int>(i);
                break;
            }
        }
    }
    m_tabCount = std::clamp(tabCount, 1, 6);
    m_tabWidthMm = std::clamp(tabWidthMm, 4.0, 120.0);
    m_tabDepthMm = std::clamp(tabDepthMm, 1.0, 30.0);
    m_clearanceMm = std::clamp(clearanceMm, 0.0, 0.5);
    m_endInsetMm = std::clamp(endInsetMm, 0.0, 100.0);
    m_paramsValid = true;
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

} // namespace TubeCAD::App
