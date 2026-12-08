// libs/TubeCAD.App/tools/solid/SweepLoftTools.cpp
// SweepTool (B2-05a) + shared Boss/Cut compound commit helpers (LoftTool split to LoftTool.cpp).
#include "SweepLoftTools.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/BooleanFeature.h>
#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRepCheck_Analyzer.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>

#include <algorithm>
#include <cmath>
#include <utility>
#include <variant>

namespace TubeCAD::App {

namespace {

class AddCutCompoundFeatureCommand : public QUndoCommand {
public:
    AddCutCompoundFeatureCommand(Model::PartDocument* doc, std::unique_ptr<Model::IFeature> toolFeature,
                                 std::unique_ptr<Model::BooleanFeature> cutFeature, const QString& text)
        : QUndoCommand(text), m_doc(doc)
        , m_toolFeature(std::move(toolFeature)), m_cutFeature(std::move(cutFeature))
        , m_toolId(m_toolFeature ? m_toolFeature->id() : -1)
        , m_cutId(m_cutFeature ? m_cutFeature->id() : -1) {}

    void redo() override {
        if (!m_doc) return;
        if (m_toolFeature && m_cutFeature) {
            m_toolId = m_toolFeature->id(); m_cutId = m_cutFeature->id();
            m_doc->addFeature(std::move(m_toolFeature)); m_doc->addFeature(std::move(m_cutFeature));
            m_doc->recompute();
        } else {
            if (m_detachedTool.feature) m_doc->restoreDetachedFeature(std::move(m_detachedTool));
            if (m_detachedCut.feature) m_doc->restoreDetachedFeature(std::move(m_detachedCut));
        }
    }

    void undo() override {
        if (!m_doc) return;
        if (m_cutId >= 0) m_detachedCut = m_doc->detachFeatureForUndo(m_cutId);
        if (m_toolId >= 0) m_detachedTool = m_doc->detachFeatureForUndo(m_toolId);
    }

private:
    QPointer<Model::PartDocument> m_doc;
    std::unique_ptr<Model::IFeature> m_toolFeature;
    std::unique_ptr<Model::BooleanFeature> m_cutFeature;
    Model::DetachedFeatureRecord m_detachedTool, m_detachedCut;
    int m_toolId = -1, m_cutId = -1;
};

} // namespace

namespace detail {

bool sketchHasNonConstGeom(const Model::Sketch* sk) {
    if (!sk) return false;
    for (const auto* e : sk->entities()) if (e && !e->isConstruction()) return true;
    return false;
}

bool planesCoplanarCheck(const Geometry::Plane& a, const Geometry::Plane& b) {
    return std::abs(a.normal().dot(b.normal())) >= 1.0 - 1e-6 && a.distance(b.origin()) <= 1e-4;
}

int indexOfSketchId(const std::vector<int>& ids, int id) {
    for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == id) return static_cast<int>(i);
    return 0;
}

QStringList labelsForSketchIds(Model::PartDocument* doc, const std::vector<int>& ids) {
    QStringList out;
    if (doc) for (int id : ids) if (auto* sk = doc->sketch(id)) out.append(sk->name());
    if (out.isEmpty()) out.append(QStringLiteral("(None)"));
    return out;
}

void applyCommonSweepLoftProps(const QString& key, const PropertyValue& value,
                               bool& isCut, int& targetBodyFeatureId, QString& customName) {
    if (key == QLatin1String("isCut")) { if (const auto* b = std::get_if<bool>(&value)) isCut = *b; }
    else if (key == QLatin1String("operation")) {
        if (const auto* idx = std::get_if<int>(&value)) isCut = (*idx == 1);
        else if (const auto* s = std::get_if<QString>(&value)) isCut = (s->compare(QLatin1String("Cut"), Qt::CaseInsensitive) == 0);
    } else if (key == QLatin1String("targetBodyFeatureId") || key == QLatin1String("targetFeatureId")) {
        if (const auto* id = std::get_if<int>(&value)) targetBodyFeatureId = *id;
    } else if (key == QLatin1String("name")) {
        if (const auto* s = std::get_if<QString>(&value)) customName = s->trimmed();
    }
}

void assignChoiceByIndex(const PropertyValue& value, const std::vector<int>& choices, int& dstId) {
    if (const auto* idx = std::get_if<int>(&value); idx && *idx >= 0 && *idx < static_cast<int>(choices.size())) {
        dstId = choices[static_cast<size_t>(*idx)];
    }
}

std::unique_ptr<QUndoCommand> finalizeBossOrCutSolidFeature(
    Model::PartDocument* doc, std::unique_ptr<Model::IFeature> feat,
    bool isCut, int targetBodyId, const QString& bossLabel,
    const QString& cutPrefix, const QString& errCode, const ToolContext& ctx) {
    if (!isCut) return std::make_unique<AddSolidFeatureCommand>(doc, std::move(feat), bossLabel);
    Model::IFeature* target = findTargetActiveFeature(doc, targetBodyId);
    if (!target) return nullptr;
    auto cut = std::make_unique<Model::BooleanFeature>(doc->nextObjectId());
    cut->setName(QStringLiteral("%1%2").arg(cutPrefix).arg(cut->id()));
    cut->setBooleanType(Model::BooleanType::Cut);
    cut->setFirstShape(target);
    cut->setSecondShape(feat.get());

    bool cutOk = false;
    QString failReason;
    try {
        if (cut->recompute() && !cut->shape().IsNull()) {
            TopExp_Explorer solidExp(cut->shape(), TopAbs_SOLID);
            if (!solidExp.More()) {
                failReason = QStringLiteral("%1 would remove the entire target body.").arg(cutPrefix);
            } else if (BRepCheck_Analyzer(cut->shape()).IsValid() != Standard_True) {
                failReason = QStringLiteral("%1 produced an invalid B-Rep solid.").arg(cutPrefix);
            } else {
                const double volBefore = computeShapeVolumeMm3(target->shape());
                const double volAfter = computeShapeVolumeMm3(cut->shape());
                if (volAfter <= 1e-6) failReason = QStringLiteral("%1 would remove the entire target body.").arg(cutPrefix);
                else if (!(volAfter < volBefore - 1e-3)) failReason = QStringLiteral("%1 did not remove material from target body.").arg(cutPrefix);
                else cutOk = true;
            }
        } else {
            failReason = cut->errorMessage().isEmpty() ? QStringLiteral("%1 Boolean cut failed.").arg(cutPrefix) : cut->errorMessage();
        }
    } catch (const Standard_Failure& e) {
        failReason = QStringLiteral("%1 OCCT error: %2").arg(cutPrefix, QString::fromLatin1(e.GetMessageString()));
    }
    if (!cutOk) {
        if (ctx.setValidationSummary) ctx.setValidationSummary(ValidationSummary::error(errCode, failReason));
        return nullptr;
    }
    return std::make_unique<AddCutCompoundFeatureCommand>(
        doc, std::move(feat), std::move(cut), bossLabel + QStringLiteral(" Cut"));
}

} // namespace detail

// === SweepTool (part.sweep) ===

SweepTool::SweepTool(Model::PartDocument* document) : m_document(document) { populateDefaults(); }

void SweepTool::setPicked3DEdgePath(const std::vector<Model::TopoRef>& refs, int sourceBodyId)
{
    m_pathEdgeRefs = refs;
    m_pathSourceBodyId = sourceBodyId;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SweepTool::populateDefaults() {
    m_profileChoiceIds.clear();
    m_pathChoiceIds.clear();
    if (!m_document) return;

    for (auto* sk : m_document->sketches()) {
        if (!sk) continue;
        if (sk->isClosed()) m_profileChoiceIds.push_back(sk->id());
        if (detail::sketchHasNonConstGeom(sk)) m_pathChoiceIds.push_back(sk->id());
    }

    const bool profInChoices = std::find(m_profileChoiceIds.begin(), m_profileChoiceIds.end(), m_profileSketchId) != m_profileChoiceIds.end();
    if (m_profileSketchId < 0 || !profInChoices || !resolveProfileSketch()) {
        m_profileSketchId = -1;
        for (auto it = m_profileChoiceIds.rbegin(); it != m_profileChoiceIds.rend(); ++it) {
            if (auto* sk = m_document->sketch(*it); sk && !m_document->isSketchUsedByFeature(sk)) { m_profileSketchId = *it; break; }
        }
        if (m_profileSketchId < 0 && !m_profileChoiceIds.empty()) m_profileSketchId = m_profileChoiceIds.back();
    }

    const bool pathInChoices = std::find(m_pathChoiceIds.begin(), m_pathChoiceIds.end(), m_pathSketchId) != m_pathChoiceIds.end();
    if (m_pathSketchId < 0 || (m_profileMode == Model::SweepProfileMode::SketchProfile && m_pathSketchId == m_profileSketchId) || !pathInChoices || !resolvePathSketch()) {
        m_pathSketchId = -1;
        auto pickPath = [&](bool requireOpen, bool requireUnused) {
            for (auto it = m_pathChoiceIds.rbegin(); it != m_pathChoiceIds.rend(); ++it) {
                if (m_profileMode == Model::SweepProfileMode::SketchProfile && *it == m_profileSketchId) continue;
                auto* sk = m_document->sketch(*it);
                if (!sk || (requireOpen && sk->isClosed()) || (requireUnused && m_document->isSketchUsedByFeature(sk))) continue;
                m_pathSketchId = *it; return;
            }
        };
        pickPath(true, true);
        if (m_pathSketchId < 0) pickPath(true, false);
        if (m_pathSketchId < 0) pickPath(false, false);
    }
}

Model::Sketch* SweepTool::resolveProfileSketch() const {
    auto* sk = (m_document && m_profileSketchId >= 0) ? m_document->sketch(m_profileSketchId) : nullptr;
    return (sk && sk->isClosed()) ? sk : nullptr;
}

Model::Sketch* SweepTool::resolvePathSketch() const {
    auto* sk = (m_document && m_pathSketchId >= 0) ? m_document->sketch(m_pathSketchId) : nullptr;
    return (sk && detail::sketchHasNonConstGeom(sk)) ? sk : nullptr;
}

CommandDescriptor SweepTool::descriptor() const {
    return {QStringLiteral("part.sweep"), QStringLiteral("Sweep"), WorkflowTab::Solid3D,
            QStringLiteral("Create"), QStringLiteral("sweep"), QString(),
            QStringLiteral("Sweep a closed 2D profile OR 1-Click Circular Pipe along a 2D path or 3D edge"), false};
}

PropertySchema SweepTool::propertySchema() const {
    PropertySchema schema;
    const bool isCirc = (m_profileMode == Model::SweepProfileMode::CircularProfile);
    schema.addField(SegmentedToggleField{QStringLiteral("profileMode"), QStringLiteral("Profile Type"),
        {QStringLiteral("Sketch Profile"), QStringLiteral("Circular Profile")}, isCirc ? 1 : 0});
    if (isCirc) {
        schema.addField(NumericExprField{QStringLiteral("circularDiameterMm"), QStringLiteral("Diameter (Ø)"),
            QStringLiteral("mm"), 0.5, 2000.0, 2.0, m_circularDiaMm});
        schema.addField(NumericExprField{QStringLiteral("pipeWallMm"), QStringLiteral("Pipe Wall (0=Solid)"),
            QStringLiteral("mm"), 0.0, 500.0, 0.5, m_pipeWallMm});
    } else {
        schema.addField(SegmentedToggleField{QStringLiteral("profileIndex"), QStringLiteral("Profile Sketch"),
            detail::labelsForSketchIds(m_document.data(), m_profileChoiceIds), detail::indexOfSketchId(m_profileChoiceIds, m_profileSketchId)});
    }
    const int pickedCount = (!isCirc && resolveProfileSketch() ? 1 : 0) + ((resolvePathSketch() || !m_pathEdgeRefs.empty()) ? 1 : 0);
    schema.addField(PickSlotField{QStringLiteral("pickSketches"),
        isCirc ? QStringLiteral("Click Path Sketch or 3D Edge") : QStringLiteral("Click Profile & Path Sketches"),
        0U, pickedCount, 2, false});
    schema.addField(SegmentedToggleField{QStringLiteral("pathIndex"), QStringLiteral("Path Sketch"),
        detail::labelsForSketchIds(m_document.data(), m_pathChoiceIds), detail::indexOfSketchId(m_pathChoiceIds, m_pathSketchId)});
    schema.addField(CheckboxField{QStringLiteral("mergeResult"), QStringLiteral("Merge Result"), m_mergeResult});
    schema.addField(CheckboxField{QStringLiteral("isCut"), QStringLiteral("Cut from Active Body"), m_isCut});
    schema.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Sweep"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void SweepTool::onActivate(ToolContext& ctx) {
    m_ctx = ctx;
    populateDefaults();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Sweep: choose Sketch or Circular Profile, pick Path sketch/3D edge, then OK"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SweepTool::onEntityPicked(const PickHit& hit) {
    if (hit.entityId >= 0 && m_document) {
        if (auto* cf = dynamic_cast<Model::SubD3DCurveFeature*>(m_document->feature(hit.entityId)); cf && cf->isValid()) {
            const auto refs = cf->capturePathEdgeRefs();
            if (!refs.empty()) {
                setPicked3DEdgePath(refs, cf->id());
                return;
            }
        }
        if (m_document->feature(hit.entityId) != nullptr) {
            m_targetBodyFeatureId = hit.entityId;
        } else if (auto* sk = m_document->sketch(hit.entityId)) {
            if (m_profileMode == Model::SweepProfileMode::CircularProfile) {
                if (detail::sketchHasNonConstGeom(sk)) { m_pathSketchId = hit.entityId; m_pathEdgeRefs.clear(); }
            } else if (!sk->isClosed() && detail::sketchHasNonConstGeom(sk)) {
                m_pathSketchId = hit.entityId; m_pathEdgeRefs.clear();
            } else if (sk->isClosed()) {
                if (m_profileSketchId < 0 || hit.entityId == m_pathSketchId) {
                    m_profileSketchId = hit.entityId;
                    if (m_pathSketchId == m_profileSketchId) m_pathSketchId = -1;
                } else if (m_pathSketchId < 0 && hit.entityId != m_profileSketchId) {
                    m_pathSketchId = hit.entityId;
                } else {
                    m_profileSketchId = hit.entityId;
                }
            }
        }
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SweepTool::onPropertyChanged(const QString& key, const PropertyValue& value) {
    if (key == QLatin1String("profileMode")) {
        if (const auto* idx = std::get_if<int>(&value)) m_profileMode = (*idx == 1) ? Model::SweepProfileMode::CircularProfile : Model::SweepProfileMode::SketchProfile;
        else if (const auto* s = std::get_if<QString>(&value)) m_profileMode = s->contains(QLatin1String("Circ"), Qt::CaseInsensitive) ? Model::SweepProfileMode::CircularProfile : Model::SweepProfileMode::SketchProfile;
        populateDefaults();
    } else if (key == QLatin1String("circularDiameterMm")) {
        m_circularDiaMm = parseNumericProperty(value, QStringLiteral("mm"), m_diaValid);
    } else if (key == QLatin1String("pipeWallMm") || key == QLatin1String("thinWallThicknessMm")) {
        m_pipeWallMm = parseNumericProperty(value, QStringLiteral("mm"), m_wallValid);
    } else if (key == QLatin1String("mergeResult")) {
        if (const auto* b = std::get_if<bool>(&value)) m_mergeResult = *b;
    } else if (key == QLatin1String("profileIndex")) detail::assignChoiceByIndex(value, m_profileChoiceIds, m_profileSketchId);
    else if (key == QLatin1String("pathIndex")) { detail::assignChoiceByIndex(value, m_pathChoiceIds, m_pathSketchId); m_pathEdgeRefs.clear(); }
    else if (key == QLatin1String("profileSketchId")) { if (const auto* id = std::get_if<int>(&value)) m_profileSketchId = *id; }
    else if (key == QLatin1String("pathSketchId")) { if (const auto* id = std::get_if<int>(&value)) { m_pathSketchId = *id; m_pathEdgeRefs.clear(); } }
    else detail::applyCommonSweepLoftProps(key, value, m_isCut, m_targetBodyFeatureId, m_customName);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary SweepTool::validate() const {
    if (!m_document) return ValidationSummary::error(QStringLiteral("NO_DOC"), QStringLiteral("No active PartDocument is attached."));
    const bool hasEdgePath = !m_pathEdgeRefs.empty() && m_document->feature(m_pathSourceBodyId) != nullptr;
    Model::Sketch* path = resolvePathSketch();
    if (!hasEdgePath && !path) return ValidationSummary::error(QStringLiteral("NO_PATH"), QStringLiteral("Select a path sketch or 3D B-Rep edge for Sweep."));

    if (m_profileMode == Model::SweepProfileMode::CircularProfile) {
        if (!m_diaValid || !std::isfinite(m_circularDiaMm) || m_circularDiaMm <= 0.1)
            return ValidationSummary::error(QStringLiteral("INVALID_DIA"), QStringLiteral("Circular diameter must be > 0.1 mm."));
        if (!m_wallValid || !std::isfinite(m_pipeWallMm) || m_pipeWallMm < 0.0 ||
            (m_pipeWallMm > 1e-4 && m_pipeWallMm >= 0.5 * m_circularDiaMm - 0.05))
            return ValidationSummary::error(QStringLiteral("INVALID_WALL"), QStringLiteral("Pipe wall must be 0 (solid) or < radius."));
    } else {
        if (!hasEdgePath && m_document->sketches().size() < 2)
            return ValidationSummary::error(QStringLiteral("NEED_TWO_SKETCHES"), QStringLiteral("Sketch Sweep requires 2 sketches (closed profile + path), or switch to Circular Profile."));
        Model::Sketch* profile = resolveProfileSketch();
        if (!profile) return ValidationSummary::error(QStringLiteral("NO_PROFILE"), QStringLiteral("Select a closed 2D profile sketch for Sweep."));
        if (!hasEdgePath && profile == path) return ValidationSummary::error(QStringLiteral("SAME_SKETCH"), QStringLiteral("Sweep profile and path sketches must be different."));
    }
    if (m_isCut && !findTargetActiveFeature(m_document.data(), m_targetBodyFeatureId))
        return ValidationSummary::error(QStringLiteral("NO_BODY"), QStringLiteral("Sweep Cut requires an active 3D solid body."));
    return ValidationSummary::ok();
}

void SweepTool::configureSweep(Model::SweepFeature& sw) const {
    sw.setProfileMode(m_profileMode);
    sw.setCircularDiameterMm(m_circularDiaMm);
    sw.setThinWallThicknessMm(m_pipeWallMm);
    if (m_profileMode == Model::SweepProfileMode::SketchProfile) sw.setProfileSketch(resolveProfileSketch());
    if (!m_pathEdgeRefs.empty() && m_document && m_document->feature(m_pathSourceBodyId)) {
        sw.setPathEdgeRefs(m_pathEdgeRefs, m_document->feature(m_pathSourceBodyId));
    } else {
        sw.setPathSketch(resolvePathSketch());
    }
    if (!m_isCut && m_mergeResult) {
        if (auto* tb = findTargetActiveFeature(m_document.data(), m_targetBodyFeatureId)) {
            sw.setMergeResult(true);
            sw.setMergeTargetFeature(tb);
        }
    }
}

bool SweepTool::isReadyToPreview() const { const auto s = validate(); return s.valid && !s.hasErrors(); }

TopoDS_Shape SweepTool::buildPreviewShape(bool& outIsCut) const {
    outIsCut = m_isCut;
    if (!isReadyToPreview() || !m_document) return TopoDS_Shape();
    Model::SweepFeature prev(-994);
    configureSweep(prev);
    return prev.recompute() ? prev.shape() : TopoDS_Shape();
}

std::unique_ptr<QUndoCommand> SweepTool::commit() {
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_document) return nullptr;
    auto sweep = std::make_unique<Model::SweepFeature>(m_document->nextObjectId());
    if (!m_customName.isEmpty()) sweep->setName(m_customName);
    configureSweep(*sweep);
    if (!sweep->recompute()) {
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("SWEEP_FAILED"), sweep->errorMessage()));
        return nullptr;
    }
    return detail::finalizeBossOrCutSolidFeature(m_document.data(), std::move(sweep), m_isCut, m_targetBodyFeatureId,
                                                 QStringLiteral("Sweep"), QStringLiteral("SweepCut"), QStringLiteral("SWEEP_CUT_FAILED"), m_ctx);
}

void SweepTool::onCancel() { m_profileSketchId = m_pathSketchId = m_targetBodyFeatureId = m_pathSourceBodyId = -1; m_pathEdgeRefs.clear(); }

QString SweepTool::liveMetricText() const {
    const QString pathName = !m_pathEdgeRefs.empty()
        ? QStringLiteral("%1 3D Edge(s)").arg(m_pathEdgeRefs.size())
        : (resolvePathSketch() ? resolvePathSketch()->name() : QStringLiteral("?"));
    if (m_profileMode == Model::SweepProfileMode::CircularProfile) {
        const QString wallStr = (m_pipeWallMm > 1e-4) ? QStringLiteral(" t=%1 mm").arg(m_pipeWallMm, 0, 'f', 1) : QStringLiteral(" Solid");
        return QStringLiteral("%1 Circular Ø%2%3 along %4").arg(m_isCut ? QStringLiteral("Cut") : QStringLiteral("Boss")).arg(m_circularDiaMm, 0, 'f', 1).arg(wallStr, pathName);
    }
    Model::Sketch* profile = resolveProfileSketch();
    if (!profile || pathName == QLatin1String("?")) return QStringLiteral("Pick closed Profile + Path (or switch to Circular Profile)");
    return QStringLiteral("%1 %2 along %3").arg(m_isCut ? QStringLiteral("Cut") : QStringLiteral("Boss"), profile->name(), pathName);
}

DiagnosticSeverity SweepTool::liveMetricSeverity() const {
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

} // namespace TubeCAD::App
