// libs/TubeCAD.App/tools/solid/LoftTool.cpp
// Interactive 3D Loft tool (2+ sections, Auto-Untwist Connectors, Normal-to-Profile, Guide Curves & Merge).
#include "SweepLoftTools.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/LoftFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <algorithm>
#include <cmath>
#include <variant>

namespace TubeCAD::App {

LoftTool::LoftTool(Model::PartDocument* document) : m_document(document) { populateDefaults(); }

void LoftTool::clearPickedSections()
{
    m_pickedSectionIds.clear();
    m_startSketchId = -1;
    m_endSketchId = -1;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void LoftTool::populateDefaults()
{
    m_sectionChoiceIds.clear();
    m_guideChoiceIds.clear();
    if (!m_document) return;

    for (auto* sk : m_document->sketches()) {
        if (!sk) continue;
        if (sk->isClosed()) m_sectionChoiceIds.push_back(sk->id());
        else if (detail::sketchHasNonConstGeom(sk)) m_guideChoiceIds.push_back(sk->id());
    }

    std::vector<Model::Sketch*> choiceSketches;
    choiceSketches.reserve(m_sectionChoiceIds.size());
    for (int id : m_sectionChoiceIds) if (auto* sk = m_document->sketch(id)) choiceSketches.push_back(sk);

    if (m_pickedSectionIds.size() >= 2) return;

    const bool startIn = std::find(m_sectionChoiceIds.begin(), m_sectionChoiceIds.end(), m_startSketchId) != m_sectionChoiceIds.end();
    const bool endIn = std::find(m_sectionChoiceIds.begin(), m_sectionChoiceIds.end(), m_endSketchId) != m_sectionChoiceIds.end();
    Model::Sketch* curStart = startIn ? resolveStartSketch() : nullptr;
    Model::Sketch* curEnd = endIn ? resolveEndSketch() : nullptr;
    if (curStart && curEnd && curStart != curEnd && !detail::planesCoplanarCheck(curStart->plane(), curEnd->plane())) {
        m_pickedSectionIds = {m_startSketchId, m_endSketchId};
        return;
    }

    m_startSketchId = m_endSketchId = -1;
    for (size_t j = choiceSketches.size(); j > 1 && m_startSketchId < 0; --j) {
        for (size_t i = j - 1; i > 0; --i) {
            if (!detail::planesCoplanarCheck(choiceSketches[i - 1]->plane(), choiceSketches[j - 1]->plane())) {
                m_startSketchId = choiceSketches[i - 1]->id();
                m_endSketchId = choiceSketches[j - 1]->id();
                break;
            }
        }
    }
    if (m_startSketchId < 0 && choiceSketches.size() >= 2) {
        m_startSketchId = choiceSketches[choiceSketches.size() - 2]->id();
        m_endSketchId = choiceSketches[choiceSketches.size() - 1]->id();
    } else if (m_startSketchId < 0 && choiceSketches.size() == 1) {
        m_startSketchId = choiceSketches[0]->id();
    }
    m_pickedSectionIds.clear();
    if (m_startSketchId >= 0) m_pickedSectionIds.push_back(m_startSketchId);
    if (m_endSketchId >= 0 && m_endSketchId != m_startSketchId) m_pickedSectionIds.push_back(m_endSketchId);
}

std::vector<Model::Sketch*> LoftTool::resolveOrderedSections() const
{
    std::vector<Model::Sketch*> out;
    if (!m_document) return out;
    if (m_pickedSectionIds.size() >= 2) {
        for (int id : m_pickedSectionIds) {
            if (auto* sk = m_document->sketch(id); sk && sk->isClosed()) out.push_back(sk);
        }
        return out;
    }
    if (auto* s = resolveStartSketch()) out.push_back(s);
    if (auto* e = resolveEndSketch(); e && (out.empty() || out.front() != e)) out.push_back(e);
    return out;
}

Model::Sketch* LoftTool::resolveStartSketch() const
{
    auto* sk = (m_document && m_startSketchId >= 0) ? m_document->sketch(m_startSketchId) : nullptr;
    return (sk && sk->isClosed()) ? sk : nullptr;
}

Model::Sketch* LoftTool::resolveEndSketch() const
{
    auto* sk = (m_document && m_endSketchId >= 0) ? m_document->sketch(m_endSketchId) : nullptr;
    return (sk && sk->isClosed()) ? sk : nullptr;
}

CommandDescriptor LoftTool::descriptor() const
{
    return {QStringLiteral("part.loft"), QStringLiteral("Loft"), WorkflowTab::Solid3D,
            QStringLiteral("Create"), QStringLiteral("loft"), QString(),
            QStringLiteral("Loft solid across 2+ closed sketches with Connectors, Normal-to-Profile & Guide Curves"), false};
}

PropertySchema LoftTool::propertySchema() const
{
    PropertySchema schema;
    const QStringList labels = detail::labelsForSketchIds(m_document.data(), m_sectionChoiceIds);
    schema.addField(PickSlotField{QStringLiteral("sections"),
        QStringLiteral("Click 2+ Section Sketches in 3D"), 0U, static_cast<int>(m_pickedSectionIds.size()), 32, false});
    schema.addField(SegmentedToggleField{QStringLiteral("startIndex"), QStringLiteral("Start Section"), labels, detail::indexOfSketchId(m_sectionChoiceIds, m_startSketchId)});
    schema.addField(SegmentedToggleField{QStringLiteral("endIndex"), QStringLiteral("End Section"), labels, detail::indexOfSketchId(m_sectionChoiceIds, m_endSketchId)});
    schema.addField(SegmentedToggleField{QStringLiteral("startConstraint"), QStringLiteral("Start Tangent"),
        {QStringLiteral("None"), QStringLiteral("Normal to Profile")}, m_startConstraint == Model::LoftEndConstraint::NormalToProfile ? 1 : 0});
    schema.addField(SegmentedToggleField{QStringLiteral("endConstraint"), QStringLiteral("End Tangent"),
        {QStringLiteral("None"), QStringLiteral("Normal to Profile")}, m_endConstraint == Model::LoftEndConstraint::NormalToProfile ? 1 : 0});
    schema.addField(SliderField{QStringLiteral("connectorTwistDeg"), QStringLiteral("Connector Twist"), -180.0, 180.0, m_connectorTwistDeg});
    QStringList guideLabels{QStringLiteral("(None)")};
    int gIdx = 0;
    for (size_t i = 0; i < m_guideChoiceIds.size(); ++i) {
        if (auto* gsk = m_document ? m_document->sketch(m_guideChoiceIds[i]) : nullptr) {
            guideLabels.append(gsk->name());
            if (m_guideChoiceIds[i] == m_guideSketchId) gIdx = static_cast<int>(i) + 1;
        }
    }
    schema.addField(SegmentedToggleField{QStringLiteral("guideIndex"), QStringLiteral("Guide Curve"), guideLabels, gIdx});
    schema.addField(CheckboxField{QStringLiteral("ruled"), QStringLiteral("Ruled Transition"), m_ruled});
    schema.addField(CheckboxField{QStringLiteral("mergeResult"), QStringLiteral("Merge Result"), m_mergeResult});
    schema.addField(CheckboxField{QStringLiteral("isCut"), QStringLiteral("Cut from Active Body"), m_isCut});
    schema.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Loft"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void LoftTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    populateDefaults();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Loft: pick 2+ closed sections in order, set Normal/Guide/Connectors, then OK"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void LoftTool::onEntityPicked(const PickHit& hit)
{
    if (hit.entityId >= 0 && m_document) {
        if (m_document->feature(hit.entityId) != nullptr) {
            m_targetBodyFeatureId = hit.entityId;
        } else if (auto* sk = m_document->sketch(hit.entityId)) {
            if (sk->isClosed()) {
                auto it = std::find(m_pickedSectionIds.begin(), m_pickedSectionIds.end(), hit.entityId);
                if (it != m_pickedSectionIds.end()) m_pickedSectionIds.erase(it);
                else m_pickedSectionIds.push_back(hit.entityId);
                m_startSketchId = m_pickedSectionIds.empty() ? -1 : m_pickedSectionIds.front();
                m_endSketchId = (m_pickedSectionIds.size() >= 2) ? m_pickedSectionIds.back() : -1;
            } else if (detail::sketchHasNonConstGeom(sk)) {
                m_guideSketchId = hit.entityId;
            }
        }
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void LoftTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    auto syncPair = [this]() {
        m_pickedSectionIds.clear();
        if (m_startSketchId >= 0) m_pickedSectionIds.push_back(m_startSketchId);
        if (m_endSketchId >= 0 && m_endSketchId != m_startSketchId) m_pickedSectionIds.push_back(m_endSketchId);
    };
    if (key == QLatin1String("startIndex")) { detail::assignChoiceByIndex(value, m_sectionChoiceIds, m_startSketchId); syncPair(); }
    else if (key == QLatin1String("endIndex")) { detail::assignChoiceByIndex(value, m_sectionChoiceIds, m_endSketchId); syncPair(); }
    else if (key == QLatin1String("startSketchId")) { if (const auto* id = std::get_if<int>(&value)) { m_startSketchId = *id; syncPair(); } }
    else if (key == QLatin1String("endSketchId")) { if (const auto* id = std::get_if<int>(&value)) { m_endSketchId = *id; syncPair(); } }
    else if (key == QLatin1String("startConstraint")) {
        if (const auto* idx = std::get_if<int>(&value)) m_startConstraint = (*idx == 1) ? Model::LoftEndConstraint::NormalToProfile : Model::LoftEndConstraint::None;
    } else if (key == QLatin1String("endConstraint")) {
        if (const auto* idx = std::get_if<int>(&value)) m_endConstraint = (*idx == 1) ? Model::LoftEndConstraint::NormalToProfile : Model::LoftEndConstraint::None;
    } else if (key == QLatin1String("connectorTwistDeg")) {
        if (const auto* d = std::get_if<double>(&value)) m_connectorTwistDeg = std::clamp(*d, -180.0, 180.0);
    } else if (key == QLatin1String("guideIndex")) {
        if (const auto* idx = std::get_if<int>(&value)) {
            m_guideSketchId = (*idx > 0 && static_cast<size_t>(*idx - 1) < m_guideChoiceIds.size()) ? m_guideChoiceIds[static_cast<size_t>(*idx - 1)] : -1;
        }
    } else if (key == QLatin1String("guideSketchId")) {
        if (const auto* id = std::get_if<int>(&value)) m_guideSketchId = *id;
    } else if (key == QLatin1String("ruled")) { if (const auto* b = std::get_if<bool>(&value)) m_ruled = *b; }
    else if (key == QLatin1String("mergeResult")) { if (const auto* b = std::get_if<bool>(&value)) m_mergeResult = *b; }
    else detail::applyCommonSweepLoftProps(key, value, m_isCut, m_targetBodyFeatureId, m_customName);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary LoftTool::validate() const
{
    if (!m_document) return ValidationSummary::error(QStringLiteral("NO_DOC"), QStringLiteral("No active PartDocument is attached."));
    const auto secs = resolveOrderedSections();
    if (secs.size() < 2) return ValidationSummary::error(QStringLiteral("NEED_TWO_CLOSED"), QStringLiteral("Loft requires at least 2 closed 2D sketches on distinct planes."));
    for (size_t i = 1; i < secs.size(); ++i) {
        if (secs[i - 1] == secs[i]) return ValidationSummary::error(QStringLiteral("SAME_SECTION"), QStringLiteral("Consecutive Loft section sketches must be different."));
        if (detail::planesCoplanarCheck(secs[i - 1]->plane(), secs[i]->plane())) return ValidationSummary::error(QStringLiteral("COPLANAR_SECTIONS"), QStringLiteral("Loft section sketches must lie on non-coplanar planes."));
    }
    if (m_isCut && !findTargetActiveFeature(m_document.data(), m_targetBodyFeatureId)) return ValidationSummary::error(QStringLiteral("NO_BODY"), QStringLiteral("Loft Cut requires an active 3D solid body."));
    return ValidationSummary::ok();
}

void LoftTool::configureLoft(Model::LoftFeature& lf, const std::vector<Model::Sketch*>& secs) const
{
    lf.setSectionSketches(secs);
    lf.setRuled(m_ruled);
    lf.setStartConstraint(m_startConstraint);
    lf.setEndConstraint(m_endConstraint);
    if (std::abs(m_connectorTwistDeg) > 1e-4 && secs.size() >= 2ULL) {
        std::vector<double> phases(secs.size(), 0.0);
        phases.back() = m_connectorTwistDeg / 360.0;
        lf.setConnectorPhaseOffsets(phases);
    }
    if (m_guideSketchId >= 0 && m_document) {
        if (auto* g = m_document->sketch(m_guideSketchId)) lf.setGuideSketches({g});
    }
    if (!m_isCut && m_mergeResult) {
        if (auto* tb = findTargetActiveFeature(m_document.data(), m_targetBodyFeatureId)) {
            lf.setMergeResult(true);
            lf.setMergeTargetFeature(tb);
        }
    }
}

bool LoftTool::isReadyToPreview() const { const auto s = validate(); return s.valid && !s.hasErrors(); }

TopoDS_Shape LoftTool::buildPreviewShape(bool& outIsCut) const
{
    outIsCut = m_isCut;
    if (!isReadyToPreview() || !m_document) return TopoDS_Shape();
    const auto secs = resolveOrderedSections();
    if (secs.size() < 2) return TopoDS_Shape();
    Model::LoftFeature prev(-993);
    configureLoft(prev, secs);
    return prev.recompute() ? prev.shape() : TopoDS_Shape();
}

std::unique_ptr<QUndoCommand> LoftTool::commit()
{
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_document) return nullptr;
    const auto secs = resolveOrderedSections();
    if (secs.size() < 2) return nullptr;
    auto loft = std::make_unique<Model::LoftFeature>(m_document->nextObjectId());
    if (!m_customName.isEmpty()) loft->setName(m_customName);
    configureLoft(*loft, secs);
    if (!loft->recompute()) {
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("LOFT_FAILED"), loft->errorMessage()));
        return nullptr;
    }
    return detail::finalizeBossOrCutSolidFeature(m_document.data(), std::move(loft), m_isCut, m_targetBodyFeatureId,
                                                 QStringLiteral("Loft"), QStringLiteral("LoftCut"), QStringLiteral("LOFT_CUT_FAILED"), m_ctx);
}

void LoftTool::onCancel() { m_pickedSectionIds.clear(); m_startSketchId = m_endSketchId = m_guideSketchId = m_targetBodyFeatureId = -1; m_connectorTwistDeg = 0.0; }

QString LoftTool::liveMetricText() const
{
    const auto secs = resolveOrderedSections();
    if (secs.size() < 2) return QStringLiteral("Click 2+ non-coplanar closed sketches (%1 picked)").arg(secs.size());
    for (size_t i = 1; i < secs.size(); ++i) {
        if (detail::planesCoplanarCheck(secs[i - 1]->plane(), secs[i]->plane()))
            return QStringLiteral("%1 & %2 are coplanar — pick distinct planes").arg(secs[i - 1]->name(), secs[i]->name());
    }
    QStringList chain;
    for (auto* sk : secs) chain.append(sk->name());
    return QStringLiteral("%1 %2 (%3, %4 secs)").arg(m_isCut ? QStringLiteral("Cut") : QStringLiteral("Boss"), chain.join(QStringLiteral(" → ")), m_ruled ? QStringLiteral("Ruled") : QStringLiteral("Smooth")).arg(secs.size());
}

DiagnosticSeverity LoftTool::liveMetricSeverity() const
{
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

} // namespace TubeCAD::App
