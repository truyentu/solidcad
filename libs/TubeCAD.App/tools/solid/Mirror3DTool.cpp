// libs/TubeCAD.App/tools/solid/Mirror3DTool.cpp
#include "Mirror3DTool.h"

#include <algorithm>
#include <cmath>

namespace TubeCAD::App {

Mirror3DTool::Mirror3DTool(Model::PartDocument* document)
    : m_document(document)
{
}

CommandDescriptor Mirror3DTool::descriptor() const
{
    return {
        QStringLiteral("part.mirror_3d"),
        QStringLiteral("Mirror 3D"),
        WorkflowTab::Solid3D,
        QStringLiteral("Modify"),
        QStringLiteral("mirror_3d"),
        QString(),
        QStringLiteral("Mirror 3D solid bodies or individual features across a plane or planar face"),
        false
    };
}

PropertySchema Mirror3DTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(SegmentedToggleField{
        QStringLiteral("scope"), QStringLiteral("Scope"),
        {QStringLiteral("Bodies"), QStringLiteral("Features")},
        static_cast<int>(m_scope)});
    QStringList planeOpts{QStringLiteral("Right (YZ)"), QStringLiteral("Top (XZ)"), QStringLiteral("Front (XY)")};
    if (m_document) {
        for (const auto& rp : m_document->referencePlanes()) {
            if (rp.id > 0) planeOpts.append(rp.name);
        }
    }
    schema.addField(PickSlotField{
        QStringLiteral("mirrorPlanePick"), QStringLiteral("Mirror Plane / Planar Face"),
        0U, 0, 1, false});
    schema.addField(SegmentedToggleField{
        QStringLiteral("planeOrAxis"), QStringLiteral("Preset Plane"),
        planeOpts, std::clamp(m_planePresetIndex, 0, std::max(0, static_cast<int>(planeOpts.size()) - 1))});
    schema.addField(NumericExprField{
        QStringLiteral("planeOffsetMm"), QStringLiteral("Plane Offset"), QStringLiteral("mm"),
        -10000.0, 10000.0, 5.0, m_planeOffsetMm});
    schema.addField(PickSlotField{
        QStringLiteral("targets"),
        m_scope == Model::PatternScope::Features ? QStringLiteral("Features to Mirror") : QStringLiteral("Body to Mirror"),
        0U, 0, m_scope == Model::PatternScope::Features ? 16 : 1, false});
    if (m_scope == Model::PatternScope::Bodies) {
        schema.addField(CheckboxField{QStringLiteral("fuseWithParent"), QStringLiteral("Merge Solids"), m_mergeSolids});
    }
    schema.addField(LiveMetricBanner{
        QStringLiteral("status"), QStringLiteral("Mirror 3D"),
        liveMetricSeverity(), liveMetricText()});
    return schema;
}

void Mirror3DTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral(
            "Mirror 3D: pick a Reference Plane or Planar Solid Face, choose Bodies or Features, then click OK"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void Mirror3DTool::onEntityPicked(const PickHit& hit)
{
    if (!m_document || hit.entityId <= 0 || !m_document->feature(hit.entityId)) return;
    if (m_scope == Model::PatternScope::Features) {
        toggleSeedFeatureId(hit.entityId);
    } else {
        m_targetFeatureId = hit.entityId;
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void Mirror3DTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("scope")) {
        if (const auto* idx = std::get_if<int>(&value)) {
            m_scope = (*idx == 1) ? Model::PatternScope::Features : Model::PatternScope::Bodies;
        }
    } else if (key == QLatin1String("planeOrAxis")) {
        if (const auto* idx = std::get_if<int>(&value)) {
            m_planePresetIndex = std::max(0, *idx);
            m_hasPickedPlane = false;
            m_pickedPlaneLabel.clear();
            m_mirrorFaceRef = {};
        }
    } else if (key == QLatin1String("planeOffsetMm")) {
        m_planeOffsetMm = parseNumericProperty(value, QStringLiteral("mm"), m_planeOffsetValid);
    } else if (key == QLatin1String("fuseWithParent") || key == QLatin1String("mergeSolids")) {
        if (const auto* b = std::get_if<bool>(&value)) m_mergeSolids = *b;
    } else if (key == QLatin1String("targetFeatureId") || key == QLatin1String("targetBodyFeatureId")) {
        if (const auto* id = std::get_if<int>(&value)) m_targetFeatureId = *id;
    } else if (key == QLatin1String("seedFeatureId")) {
        if (const auto* id = std::get_if<int>(&value)) toggleSeedFeatureId(*id);
    } else if (key == QLatin1String("name")) {
        if (const auto* s = std::get_if<QString>(&value)) m_customName = s->trimmed();
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void Mirror3DTool::setMirrorPlane(const Geometry::Plane& plane, const QString& label, const Model::TopoRef& faceRef)
{
    m_hasPickedPlane = true;
    m_pickedPlane = plane;
    m_pickedPlaneLabel = label;
    m_mirrorFaceRef = faceRef;
    m_planeOffsetMm = 0.0;
    m_planeOffsetValid = true;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

Geometry::Plane Mirror3DTool::resolvedMirrorPlane() const
{
    Geometry::Plane base = Geometry::Plane::YZ();
    if (m_hasPickedPlane) {
        base = m_pickedPlane;
    } else if (m_planePresetIndex == 1) {
        base = Geometry::Plane::XZ();
    } else if (m_planePresetIndex == 2) {
        base = Geometry::Plane::XY();
    } else if (m_planePresetIndex >= 3 && m_document) {
        int customIdx = 0;
        for (const auto& rp : m_document->referencePlanes()) {
            if (rp.id <= 0) continue;
            if (customIdx == m_planePresetIndex - 3) { base = rp.plane; break; }
            ++customIdx;
        }
    }
    const Geometry::Vector3 n = base.normal().normalized();
    return Geometry::Plane(base.origin() + n * m_planeOffsetMm, n, base.xAxis());
}

QString Mirror3DTool::resolvedPlaneLabel() const
{
    if (m_hasPickedPlane && !m_pickedPlaneLabel.isEmpty()) return m_pickedPlaneLabel;
    if (m_planePresetIndex == 0) return QStringLiteral("Right (YZ)");
    if (m_planePresetIndex == 1) return QStringLiteral("Top (XZ)");
    if (m_planePresetIndex == 2) return QStringLiteral("Front (XY)");
    if (m_document) {
        int customIdx = 0;
        for (const auto& rp : m_document->referencePlanes()) {
            if (rp.id <= 0) continue;
            if (customIdx == m_planePresetIndex - 3) return rp.name;
            ++customIdx;
        }
    }
    return QStringLiteral("Right (YZ)");
}

bool Mirror3DTool::toggleSeedFeatureId(int featureId)
{
    if (!m_document || featureId <= 0 || !m_document->feature(featureId)) return false;
    const auto it = std::find(m_seedFeatureIds.begin(), m_seedFeatureIds.end(), featureId);
    if (it != m_seedFeatureIds.end()) m_seedFeatureIds.erase(it);
    else m_seedFeatureIds.push_back(featureId);
    return true;
}

bool Mirror3DTool::removeChipAt(int slotIndex, int chipIndex)
{
    if (chipIndex < 0) return false;
    if (slotIndex == 0) {
        m_hasPickedPlane = false;
        m_pickedPlaneLabel.clear();
        m_mirrorFaceRef = {};
        return true;
    }
    if (slotIndex == 1) {
        if (m_scope == Model::PatternScope::Features) {
            if (static_cast<size_t>(chipIndex) < m_seedFeatureIds.size()) {
                m_seedFeatureIds.erase(m_seedFeatureIds.begin() + chipIndex);
                return true;
            }
        } else {
            m_targetFeatureId = -1;
            return true;
        }
    }
    return false;
}

QStringList Mirror3DTool::planeChipLabels() const
{
    return {resolvedPlaneLabel()};
}

QStringList Mirror3DTool::targetChipLabels() const
{
    QStringList out;
    if (!m_document) return out;
    if (m_scope == Model::PatternScope::Features) {
        for (int sid : m_seedFeatureIds) {
            if (const auto* f = m_document->feature(sid)) out.append(f->name());
        }
    } else if (const auto* t = findTargetActiveFeature(m_document.data(), m_targetFeatureId)) {
        out.append(t->name());
    }
    return out;
}

bool Mirror3DTool::configureFeature(Model::Pattern3DFeature& feat) const
{
    if (!m_document) return false;
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return false;
    feat.setTargetBody(target);
    feat.setMode(Model::Pattern3DMode::Mirror);
    feat.setScope(m_scope);
    feat.setMirrorPlane(resolvedMirrorPlane());
    feat.setMirrorFaceRef(m_mirrorFaceRef);
    feat.setFuseWithParent(m_scope == Model::PatternScope::Features ? true : m_mergeSolids);
    if (m_scope == Model::PatternScope::Features) {
        std::vector<Model::IFeature*> seeds;
        for (int sid : m_seedFeatureIds) {
            if (auto* sf = m_document->feature(sid)) seeds.push_back(sf);
        }
        feat.setSeedFeatures(seeds);
    }
    return true;
}

ValidationSummary Mirror3DTool::validate() const
{
    if (!m_document) return ValidationSummary::error(QStringLiteral("NO_DOC"), QStringLiteral("No active PartDocument."));
    if (!findTargetActiveFeature(m_document.data(), m_targetFeatureId)) {
        return ValidationSummary::error(QStringLiteral("NO_BODY"), QStringLiteral("Mirror 3D requires an active 3D solid body."));
    }
    if (!m_planeOffsetValid || !std::isfinite(m_planeOffsetMm)) {
        return ValidationSummary::error(QStringLiteral("INVALID_OFFSET"), QStringLiteral("Plane offset must be finite."));
    }
    if (m_scope == Model::PatternScope::Features && m_seedFeatureIds.empty()) {
        return ValidationSummary::error(QStringLiteral("NO_SEEDS"), QStringLiteral("Pick 1 or more features (Hole, Cut, Boss, Rib, Fillet, Chamfer) to mirror."));
    }
    return ValidationSummary::ok();
}

bool Mirror3DTool::isReadyToPreview() const
{
    const auto s = validate();
    return s.valid && !s.hasErrors();
}

TopoDS_Shape Mirror3DTool::buildPreviewShape(bool& outIsCut) const
{
    outIsCut = false;
    if (!isReadyToPreview()) return TopoDS_Shape();
    Model::Pattern3DFeature prev(-984);
    if (!configureFeature(prev)) return TopoDS_Shape();
    return prev.recompute() ? prev.shape() : TopoDS_Shape();
}

bool Mirror3DTool::replacesTargetBodyInPreview(int* outTargetFeatureId) const
{
    auto* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (outTargetFeatureId) *outTargetFeatureId = target ? target->id() : -1;
    return target != nullptr && m_scope == Model::PatternScope::Features;
}

std::unique_ptr<QUndoCommand> Mirror3DTool::commit()
{
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_document) return nullptr;
    auto feat = std::make_unique<Model::Pattern3DFeature>(m_document->nextObjectId());
    feat->setName(m_customName.isEmpty() ? QStringLiteral("Mirror3D%1").arg(feat->id()) : m_customName);
    if (!configureFeature(*feat)) return nullptr;
    if (!feat->recompute()) {
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("MIRROR3D_FAILED"), feat->errorMessage()));
        }
        return nullptr;
    }
    return std::make_unique<AddSolidFeatureCommand>(
        m_document.data(), std::move(feat), QStringLiteral("Mirror 3D"));
}

void Mirror3DTool::onCancel()
{
    m_targetFeatureId = -1;
    m_seedFeatureIds.clear();
    m_hasPickedPlane = false;
    m_mirrorFaceRef = {};
}

QString Mirror3DTool::liveMetricText() const
{
    if (!findTargetActiveFeature(m_document.data(), m_targetFeatureId)) {
        return QStringLiteral("Waiting for an active 3D solid body");
    }
    if (m_scope == Model::PatternScope::Features) {
        return QStringLiteral("Mirror %1 feature(s) across %2").arg(m_seedFeatureIds.size()).arg(resolvedPlaneLabel());
    }
    return QStringLiteral("Mirror body across %1 | %2")
        .arg(resolvedPlaneLabel(), m_mergeSolids ? QStringLiteral("Merged into 1 solid") : QStringLiteral("2 separate bodies"));
}

DiagnosticSeverity Mirror3DTool::liveMetricSeverity() const
{
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

} // namespace TubeCAD::App
