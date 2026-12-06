// libs/TubeCAD.App/tools/solid/RibTool.cpp
#include "RibTool.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>

#include <algorithm>
#include <cmath>
#include <variant>

namespace TubeCAD::App {

namespace {

bool sketchHasRibCurves(const Model::Sketch* s)
{
    if (!s) return false;
    for (const auto* ln : s->lines()) if (ln && !ln->isConstruction()) return true;
    for (const auto* arc : s->arcs()) if (arc && !arc->isConstruction()) return true;
    return false;
}

} // namespace

RibTool::RibTool(Model::PartDocument* document)
    : m_document(document)
{
}

CommandDescriptor RibTool::descriptor() const
{
    CommandDescriptor d;
    d.id = QStringLiteral("part.rib");
    d.label = QStringLiteral("Rib");
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = QStringLiteral("Create");
    d.iconPath = QStringLiteral("rib");
    d.tooltip = QStringLiteral("Build a structural stiffener Rib / Web from open 2D sketch line(s) or arc(s) onto a 3D solid body");
    d.requiresSketchMode = false;
    return d;
}

PropertySchema RibTool::propertySchema() const
{
    PropertySchema s;
    QStringList skLabels;
    int skIdx = 0;
    if (m_document) {
        Model::Sketch* curSk = findRibSketch();
        for (auto* sk : m_document->sketches()) {
            if (!sketchHasRibCurves(sk)) continue;
            if (curSk && sk->id() == curSk->id()) skIdx = static_cast<int>(skLabels.size());
            skLabels.append(sk->name());
        }
    }
    if (skLabels.isEmpty()) skLabels.append(QStringLiteral("(None)"));

    QStringList bodyLabels;
    int bIdx = 0;
    if (m_document) {
        Model::IFeature* curB = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
        for (const auto& b : m_document->bodyRegistry().activeBodies()) {
            if (b.sourceFeatureId <= 0) continue;
            if (auto* bf = m_document->feature(b.sourceFeatureId)) {
                if (curB && bf->id() == curB->id()) bIdx = static_cast<int>(bodyLabels.size());
                bodyLabels.append(bf->name());
            }
        }
    }
    if (bodyLabels.isEmpty()) bodyLabels.append(QStringLiteral("(None)"));

    s.addField(PickSlotField{
        QStringLiteral("pickRib"), QStringLiteral("Pick Rib Sketch / Target Body"),
        0U, (findRibSketch() ? 1 : 0) + (findTargetActiveFeature(m_document.data(), m_targetFeatureId) ? 1 : 0), 2, false});
    s.addField(SegmentedToggleField{QStringLiteral("sketchIndex"), QStringLiteral("Rib Sketch"), skLabels, skIdx});
    s.addField(SegmentedToggleField{QStringLiteral("bodyIndex"), QStringLiteral("Target Body"), bodyLabels, bIdx});
    s.addField(SegmentedToggleField{
        QStringLiteral("extrudeDir"), QStringLiteral("Extrusion Direction"),
        {QStringLiteral("Parallel to Sketch"), QStringLiteral("Normal to Sketch")},
        m_extrudeDir == Model::RibExtrudeDir::ParallelToSketch ? 0 : 1});
    s.addField(SegmentedToggleField{
        QStringLiteral("thicknessSide"), QStringLiteral("Thickness Side"),
        {QStringLiteral("Both Sides"), QStringLiteral("First Side"), QStringLiteral("Second Side")},
        static_cast<int>(m_thicknessSide)});
    s.addField(NumericExprField{
        QStringLiteral("thicknessMm"), QStringLiteral("Rib Thickness"),
        QStringLiteral("mm"), 0.5, 200.0, 1.0, m_thicknessMm});
    s.addField(NumericExprField{
        QStringLiteral("draftAngleDeg"), QStringLiteral("Draft Angle"),
        QStringLiteral("deg"), 0.0, 45.0, 1.0, m_draftAngleDeg});
    s.addField(CheckboxField{
        QStringLiteral("flipMaterial"), QStringLiteral("Flip Material Side"),
        m_flipMaterialSide});
    s.addField(LiveMetricBanner{
        QStringLiteral("status"), QStringLiteral("Rib"),
        liveMetricSeverity(), liveMetricText()});
    return s;
}

void RibTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_sketchChoiceIds.clear();
    m_bodyChoiceIds.clear();
    if (m_document) {
        for (auto* sk : m_document->sketches()) {
            if (sketchHasRibCurves(sk)) m_sketchChoiceIds.push_back(sk->id());
        }
        for (const auto& b : m_document->bodyRegistry().activeBodies()) {
            if (b.sourceFeatureId > 0) m_bodyChoiceIds.push_back(b.sourceFeatureId);
        }
    }
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Rib: select open 2D sketch line(s)/arc(s) & Target Body, then click OK."));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void RibTool::onEntityPicked(const PickHit& hit)
{
    if (hit.entityId >= 0 && m_document) {
        if (m_document->sketch(hit.entityId)) m_selectedSketchId = hit.entityId;
        else if (m_document->feature(hit.entityId)) m_targetFeatureId = hit.entityId;
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void RibTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("sketchIndex")) {
        if (const auto* idx = std::get_if<int>(&value); idx && *idx >= 0 && m_document) {
            int k = 0;
            for (auto* sk : m_document->sketches()) {
                if (!sketchHasRibCurves(sk)) continue;
                if (k++ == *idx) { m_selectedSketchId = sk->id(); break; }
            }
        }
    } else if (key == QLatin1String("bodyIndex")) {
        if (const auto* idx = std::get_if<int>(&value); idx && *idx >= 0 && m_document) {
            int k = 0;
            for (const auto& b : m_document->bodyRegistry().activeBodies()) {
                if (b.sourceFeatureId <= 0 || !m_document->feature(b.sourceFeatureId)) continue;
                if (k++ == *idx) { m_targetFeatureId = b.sourceFeatureId; break; }
            }
        }
    } else if (key == QLatin1String("extrudeDir")) {
        if (const auto* idx = std::get_if<int>(&value)) {
            m_extrudeDir = (*idx == 1) ? Model::RibExtrudeDir::NormalToSketch : Model::RibExtrudeDir::ParallelToSketch;
        } else if (const auto* s = std::get_if<QString>(&value)) {
            m_extrudeDir = s->contains(QLatin1String("Normal"), Qt::CaseInsensitive)
                ? Model::RibExtrudeDir::NormalToSketch
                : Model::RibExtrudeDir::ParallelToSketch;
        }
    } else if (key == QLatin1String("thicknessSide")) {
        if (const auto* idx = std::get_if<int>(&value)) {
            m_thicknessSide = static_cast<Model::RibThicknessSide>(std::clamp(*idx, 0, 2));
        } else if (const auto* s = std::get_if<QString>(&value)) {
            if (s->contains(QLatin1String("First"), Qt::CaseInsensitive)) m_thicknessSide = Model::RibThicknessSide::FirstSide;
            else if (s->contains(QLatin1String("Second"), Qt::CaseInsensitive)) m_thicknessSide = Model::RibThicknessSide::SecondSide;
            else m_thicknessSide = Model::RibThicknessSide::BothSides;
        }
    } else if (key == QLatin1String("thicknessMm")) {
        m_thicknessMm = parseNumericProperty(value, QStringLiteral("mm"), m_thicknessValid);
    } else if (key == QLatin1String("draftAngleDeg")) {
        m_draftAngleDeg = parseNumericProperty(value, QStringLiteral("deg"), m_draftValid);
    } else if (key == QLatin1String("flipMaterial")) {
        if (const auto* b = std::get_if<bool>(&value)) m_flipMaterialSide = *b;
    } else if (key == QLatin1String("sketchId")) {
        if (const auto* id = std::get_if<int>(&value)) m_selectedSketchId = *id;
    } else if (key == QLatin1String("targetFeatureId")) {
        if (const auto* id = std::get_if<int>(&value)) m_targetFeatureId = *id;
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

Model::Sketch* RibTool::findRibSketch() const
{
    if (!m_document) return nullptr;
    if (m_selectedSketchId >= 0) {
        if (auto* s = m_document->sketch(m_selectedSketchId); sketchHasRibCurves(s)) return s;
    }
    const auto sketches = m_document->sketches();
    for (auto it = sketches.rbegin(); it != sketches.rend(); ++it) {
        if (sketchHasRibCurves(*it)) return *it;
    }
    return nullptr;
}

ValidationSummary RibTool::validate() const
{
    if (!m_document) return ValidationSummary::error(QStringLiteral("NO_DOC"), QStringLiteral("No active PartDocument."));
    if (!findTargetActiveFeature(m_document.data(), m_targetFeatureId)) {
        return ValidationSummary::error(QStringLiteral("NO_BODY"), QStringLiteral("Rib requires an active 3D solid body."));
    }
    if (!findRibSketch()) {
        return ValidationSummary::error(QStringLiteral("NO_SKETCH"), QStringLiteral("Draw at least one open 2D sketch line or arc for the Rib web."));
    }
    if (!m_thicknessValid || !std::isfinite(m_thicknessMm) || m_thicknessMm <= 0.2) {
        return ValidationSummary::error(QStringLiteral("INVALID_THICKNESS"), QStringLiteral("Rib thickness must be > 0.2 mm."));
    }
    if (!m_draftValid || !std::isfinite(m_draftAngleDeg) || m_draftAngleDeg < 0.0 || m_draftAngleDeg >= 45.0) {
        return ValidationSummary::error(QStringLiteral("INVALID_DRAFT"), QStringLiteral("Rib draft angle must be in [0, 45) deg."));
    }
    return ValidationSummary::ok();
}

bool RibTool::isReadyToPreview() const
{
    const auto s = validate();
    return s.valid && !s.hasErrors();
}

TopoDS_Shape RibTool::buildPreviewShape(bool& outIsCut) const
{
    outIsCut = false;
    if (!isReadyToPreview() || !m_document) return TopoDS_Shape();
    Model::Sketch* sk = findRibSketch();
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!sk || !target) return TopoDS_Shape();

    Model::RibFeature prev(-995);
    prev.setSketch(sk);
    prev.setTargetBody(target);
    prev.setThicknessMm(m_thicknessMm);
    prev.setThicknessSide(m_thicknessSide);
    prev.setExtrudeDir(m_extrudeDir);
    prev.setFlipMaterialSide(m_flipMaterialSide);
    prev.setDraftAngleDeg(m_draftAngleDeg);
    // B2-05c: fast web-only preview without heavy Boolean Fuse + UnifySameDomain
    return prev.buildPreviewWebShape();
}

std::unique_ptr<QUndoCommand> RibTool::commit()
{
    if (!isReadyToPreview() || !m_document) return nullptr;
    Model::Sketch* sk = findRibSketch();
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!sk || !target) return nullptr;

    auto rib = std::make_unique<Model::RibFeature>(m_document->nextObjectId());
    rib->setSketch(sk);
    rib->setTargetBody(target);
    rib->setThicknessMm(m_thicknessMm);
    rib->setThicknessSide(m_thicknessSide);
    rib->setExtrudeDir(m_extrudeDir);
    rib->setFlipMaterialSide(m_flipMaterialSide);
    rib->setDraftAngleDeg(m_draftAngleDeg);
    if (!rib->recompute()) {
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("RIB_FAILED"), rib->errorMessage()));
        }
        return nullptr;
    }
    return std::make_unique<AddSolidFeatureCommand>(m_document.data(), std::move(rib), QStringLiteral("Rib"));
}

void RibTool::onCancel()
{
    m_selectedSketchId = -1;
    m_targetFeatureId = -1;
    m_draftAngleDeg = 0.0;
}

QString RibTool::liveMetricText() const
{
    Model::Sketch* sk = findRibSketch();
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!sk || !target) return QStringLiteral("Waiting for solid body + open 2D line/arc web sketch");
    return QStringLiteral("%1 on %2 | t=%3 mm (%4)")
        .arg(sk->name(), target->name())
        .arg(m_thicknessMm, 0, 'f', 1)
        .arg(m_extrudeDir == Model::RibExtrudeDir::ParallelToSketch ? QStringLiteral("Parallel") : QStringLiteral("Normal"));
}

DiagnosticSeverity RibTool::liveMetricSeverity() const
{
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

} // namespace TubeCAD::App
