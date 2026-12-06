// libs/TubeCAD.App/tools/solid/SolidPatternTransformTools.cpp
#include "SolidPatternTransformTools.h"

#include <TubeCAD/Model/Features/Pattern3DFeature.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::App {

namespace {

bool parseIntProp(const PropertyValue& value, int& out)
{
    if (const auto* i = std::get_if<int>(&value)) { out = *i; return true; }
    if (const auto* d = std::get_if<double>(&value)) {
        if (std::isfinite(*d)) { out = static_cast<int>(std::llround(*d)); return true; }
    }
    if (const auto* s = std::get_if<QString>(&value)) {
        bool ok = false;
        const double v = s->trimmed().toDouble(&ok);
        if (ok && std::isfinite(v)) { out = static_cast<int>(std::llround(v)); return true; }
    }
    return false;
}

} // namespace

Pattern3DTool::Pattern3DTool(Model::PartDocument* document)
    : m_document(document)
{
}

CommandDescriptor Pattern3DTool::descriptor() const
{
    return {QStringLiteral("part.pattern_3d"), QStringLiteral("Pattern 3D"),
            WorkflowTab::Solid3D, QStringLiteral("Modify"), QStringLiteral("pattern_3d"),
            QString(), QStringLiteral("Linear (1D/2D) or Circular 3D pattern of bodies or features with Skip Instances"), false};
}

PropertySchema Pattern3DTool::propertySchema() const
{
    PropertySchema schema;
    const QString tabMain = QStringLiteral("Pattern");
    const QString tabAdv = QStringLiteral("Dir 2 & Skip");

    schema.addField(SegmentedToggleField{
        QStringLiteral("patternType"), QStringLiteral("Pattern Type"),
        {QStringLiteral("Linear"), QStringLiteral("Circular")},
        (m_mode == Model::Pattern3DMode::Circular) ? 1 : 0, tabMain});
    schema.addField(SegmentedToggleField{
        QStringLiteral("scope"), QStringLiteral("Scope"),
        {QStringLiteral("Bodies"), QStringLiteral("Features")},
        static_cast<int>(m_scope), tabMain});
    schema.addField(PickSlotField{
        QStringLiteral("axisPick"),
        (m_mode == Model::Pattern3DMode::Circular)
            ? QStringLiteral("Axis (Cylinder / Circle / Edge)")
            : QStringLiteral("Direction 1 (Edge / Axis)"),
        0U, 0, 1, false, tabMain});
    schema.addField(SegmentedToggleField{
        QStringLiteral("planeOrAxis"), QStringLiteral("Preset Axis"),
        {QStringLiteral("X Axis"), QStringLiteral("Y Axis"), QStringLiteral("Z Axis")},
        std::clamp(m_planeOrAxisIndex, 0, 2), tabMain});
    schema.addField(PickSlotField{
        QStringLiteral("targets"),
        (m_scope == Model::PatternScope::Features)
            ? QStringLiteral("Features to Pattern")
            : QStringLiteral("Target Body"),
        0U, 0, (m_scope == Model::PatternScope::Features) ? 16 : 1, false, tabMain});

    if (m_mode == Model::Pattern3DMode::Circular) {
        schema.addField(SegmentedToggleField{
            QStringLiteral("equalSpacing"), QStringLiteral("Angle Mode"),
            {QStringLiteral("Instance Spacing"), QStringLiteral("Equal Spacing")},
            m_equalSpacing ? 1 : 0, tabMain});
        schema.addField(NumericExprField{
            QStringLiteral("spacingOrAngle"),
            m_equalSpacing ? QStringLiteral("Total Angle") : QStringLiteral("Step Angle"),
            QStringLiteral("deg"), -360.0, 360.0, 15.0, m_spacingOrAngle, tabMain});
    } else {
        schema.addField(NumericExprField{
            QStringLiteral("spacingOrAngle"), QStringLiteral("Spacing 1"),
            QStringLiteral("mm"), -10000.0, 10000.0, 5.0, m_spacingOrAngle, tabMain});
    }
    schema.addField(NumericExprField{
        QStringLiteral("count"), QStringLiteral("Count"),
        QString(), 2.0, 128.0, 1.0, static_cast<double>(m_count), tabMain});
    schema.addField(CheckboxField{QStringLiteral("flipDir1"), QStringLiteral("Reverse Direction"), m_flipDir1, tabMain});
    if (m_scope == Model::PatternScope::Bodies) {
        schema.addField(CheckboxField{QStringLiteral("fuseWithParent"), QStringLiteral("Fuse with Parent Body"), m_fuseWithParent, tabMain});
    }

    // Tab 2: Direction 2 (Linear M x N) & Instances to Skip
    if (m_mode == Model::Pattern3DMode::Linear) {
        schema.addField(CheckboxField{QStringLiteral("dir2Enabled"), QStringLiteral("Enable Direction 2 (M × N)"), m_dir2Enabled, tabAdv});
        schema.addField(NumericExprField{QStringLiteral("spacing2Mm"), QStringLiteral("Spacing 2"), QStringLiteral("mm"), -10000.0, 10000.0, 5.0, m_spacing2Mm, tabAdv});
        schema.addField(NumericExprField{QStringLiteral("count2"), QStringLiteral("Count 2"), QString(), 1.0, 64.0, 1.0, static_cast<double>(m_count2), tabAdv});
    }
    schema.addField(PickSlotField{
        QStringLiteral("skipPick"), QStringLiteral("Instances to Skip (Click 3D Dots)"),
        0U, 0, 64, false, tabAdv});

    schema.addField(LiveMetricBanner{
        QStringLiteral("status"), QStringLiteral("Pattern 3D"),
        liveMetricSeverity(), liveMetricText()});
    return schema;
}

void Pattern3DTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral(
            "Pattern 3D: pick a Cylinder/Circle/Edge for true Axis, click 3D dots to skip instances, then click OK"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void Pattern3DTool::onEntityPicked(const PickHit& hit)
{
    if (!m_document || hit.entityId <= 0 || !m_document->feature(hit.entityId)) return;
    if (m_scope == Model::PatternScope::Features) toggleSeedFeatureId(hit.entityId);
    else m_targetFeatureId = hit.entityId;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void Pattern3DTool::setCustomMirrorPlane(const Geometry::Plane& plane, const QString& label)
{
    m_hasPickedPlane = true;
    m_pickedPlane = plane;
    m_pickedPlaneLabel = label;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void Pattern3DTool::setPickedAxis3D(const Geometry::Point3& origin, const Geometry::Vector3& dir,
                                    const QString& label, const Model::TopoRef& axisRef)
{
    if (dir.length() <= 1e-9) return;
    m_hasPickedAxis = true;
    m_pickedAxisOrigin = origin;
    m_pickedAxisDir = dir.normalized();
    m_pickedAxisLabel = label;
    m_axisTopoRef = axisRef;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void Pattern3DTool::setPickedDirection2(const Geometry::Vector3& dir, const QString& label)
{
    if (dir.length() <= 1e-9) return;
    m_dir2Enabled = true;
    m_dir2Vec = dir.normalized();
    m_dir2Label = label;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

bool Pattern3DTool::toggleSeedFeatureId(int featureId)
{
    if (!m_document || featureId <= 0 || !m_document->feature(featureId)) return false;
    const auto it = std::find(m_seedFeatureIds.begin(), m_seedFeatureIds.end(), featureId);
    if (it != m_seedFeatureIds.end()) m_seedFeatureIds.erase(it);
    else m_seedFeatureIds.push_back(featureId);
    return true;
}

bool Pattern3DTool::toggleSkippedInstance(int flatIndex)
{
    if (flatIndex <= 0) return false;
    const auto it = std::find(m_skippedIndices.begin(), m_skippedIndices.end(), flatIndex);
    if (it != m_skippedIndices.end()) m_skippedIndices.erase(it);
    else m_skippedIndices.push_back(flatIndex);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    return true;
}

bool Pattern3DTool::removeChipAt(int slotIndex, int chipIndex)
{
    if (chipIndex < 0) return false;
    if (slotIndex == 0) {
        m_hasPickedAxis = false;
        m_pickedAxisLabel.clear();
        m_axisTopoRef = {};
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
    if (slotIndex == 2 && static_cast<size_t>(chipIndex) < m_skippedIndices.size()) {
        m_skippedIndices.erase(m_skippedIndices.begin() + chipIndex);
        return true;
    }
    return false;
}

void Pattern3DTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("patternType")) {
        if (const auto* idx = std::get_if<int>(&value)) {
            m_mode = (*idx == 1) ? Model::Pattern3DMode::Circular : Model::Pattern3DMode::Linear;
            if (!m_spacingEdited) m_spacingOrAngle = (m_mode == Model::Pattern3DMode::Circular) ? 360.0 : 40.0;
        }
    } else if (key == QLatin1String("mode")) {
        // Legacy programmatic compatibility (Mirror / Linear / Circular)
        const Model::Pattern3DMode prev = m_mode;
        if (const auto* idx = std::get_if<int>(&value)) {
            m_mode = static_cast<Model::Pattern3DMode>(std::clamp(*idx, 0, 2));
        } else if (const auto* s = std::get_if<QString>(&value)) {
            if (s->compare(QLatin1String("Mirror"), Qt::CaseInsensitive) == 0) m_mode = Model::Pattern3DMode::Mirror;
            else if (s->compare(QLatin1String("Circular"), Qt::CaseInsensitive) == 0) m_mode = Model::Pattern3DMode::Circular;
            else m_mode = Model::Pattern3DMode::Linear;
        }
        if (m_mode != prev && !m_spacingEdited) {
            m_spacingOrAngle = (m_mode == Model::Pattern3DMode::Circular) ? 360.0
                : ((m_mode == Model::Pattern3DMode::Mirror) ? 0.0 : 40.0);
        }
    } else if (key == QLatin1String("scope")) {
        if (const auto* idx = std::get_if<int>(&value)) {
            m_scope = (*idx == 1) ? Model::PatternScope::Features : Model::PatternScope::Bodies;
        }
    } else if (key == QLatin1String("planeOrAxis")) {
        m_hasPickedPlane = false;
        m_hasPickedAxis = false;
        m_pickedAxisLabel.clear();
        m_axisTopoRef = {};
        if (const auto* idx = std::get_if<int>(&value)) {
            m_planeOrAxisIndex = std::max(0, *idx);
        } else if (const auto* s = std::get_if<QString>(&value)) {
            if (s->contains(QLatin1String("YZ"))) m_planeOrAxisIndex = 0;
            else if (s->contains(QLatin1String("XZ"))) m_planeOrAxisIndex = 1;
            else if (s->contains(QLatin1String("XY"))) m_planeOrAxisIndex = 2;
            else if (s->contains(QLatin1String("Y"))) m_planeOrAxisIndex = 1;
            else if (s->contains(QLatin1String("Z"))) m_planeOrAxisIndex = 2;
            else m_planeOrAxisIndex = 0;
        }
    } else if (key == QLatin1String("equalSpacing")) {
        if (const auto* b = std::get_if<bool>(&value)) m_equalSpacing = *b;
        else if (const auto* i = std::get_if<int>(&value)) m_equalSpacing = (*i != 0);
    } else if (key == QLatin1String("spacingOrAngle") || key == QLatin1String("spacingMm") || key == QLatin1String("totalAngleDeg")) {
        const QString unit = (m_mode == Model::Pattern3DMode::Circular) ? QStringLiteral("deg") : QStringLiteral("mm");
        m_spacingOrAngle = parseNumericProperty(value, unit, m_spacingValid);
        m_spacingEdited = true;
        if (m_mode == Model::Pattern3DMode::Mirror) { m_planeOffsetMm = m_spacingOrAngle; m_planeOffsetValid = m_spacingValid; }
    } else if (key == QLatin1String("count")) {
        int parsed = m_count;
        m_countValid = parseIntProp(value, parsed);
        if (m_countValid) m_count = parsed;
    } else if (key == QLatin1String("flipDir1")) {
        if (const auto* b = std::get_if<bool>(&value)) m_flipDir1 = *b;
    } else if (key == QLatin1String("dir2Enabled")) {
        if (const auto* b = std::get_if<bool>(&value)) m_dir2Enabled = *b;
    } else if (key == QLatin1String("spacing2Mm")) {
        m_spacing2Mm = parseNumericProperty(value, QStringLiteral("mm"), m_spacing2Valid);
    } else if (key == QLatin1String("count2")) {
        int parsed = m_count2;
        m_count2Valid = parseIntProp(value, parsed);
        if (m_count2Valid) m_count2 = parsed;
    } else if (key == QLatin1String("fuseWithParent")) {
        if (const auto* b = std::get_if<bool>(&value)) m_fuseWithParent = *b;
    } else if (key == QLatin1String("planeOffsetMm")) {
        m_planeOffsetMm = parseNumericProperty(value, QStringLiteral("mm"), m_planeOffsetValid);
    } else if (key == QLatin1String("targetFeatureId") || key == QLatin1String("targetBodyFeatureId")) {
        if (const auto* id = std::get_if<int>(&value)) m_targetFeatureId = *id;
    } else if (key == QLatin1String("seedFeatureId")) {
        if (const auto* id = std::get_if<int>(&value)) toggleSeedFeatureId(*id);
    } else if (key == QLatin1String("name")) {
        if (const auto* s = std::get_if<QString>(&value)) m_customName = s->trimmed();
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

Geometry::Plane Pattern3DTool::resolvedMirrorPlane() const
{
    Geometry::Plane base = m_hasPickedPlane ? m_pickedPlane
        : (m_planeOrAxisIndex == 1 ? Geometry::Plane::XZ()
          : (m_planeOrAxisIndex == 2 ? Geometry::Plane::XY() : Geometry::Plane::YZ()));
    const Geometry::Vector3 n = base.normal().normalized();
    return Geometry::Plane(base.origin() + n * m_planeOffsetMm, n, base.xAxis());
}

Geometry::Vector3 Pattern3DTool::resolvedDirectionAxis() const
{
    Geometry::Vector3 d = m_hasPickedAxis ? m_pickedAxisDir
        : (m_planeOrAxisIndex == 1 ? Geometry::Vector3::unitY()
          : (m_planeOrAxisIndex == 2 ? Geometry::Vector3::unitZ() : Geometry::Vector3::unitX()));
    return m_flipDir1 ? (d * -1.0) : d;
}

Geometry::Point3 Pattern3DTool::resolvedAxisOrigin() const
{
    return m_hasPickedAxis ? m_pickedAxisOrigin : Geometry::Point3::origin();
}

QString Pattern3DTool::resolvedPlaneLabel() const
{
    if (m_hasPickedAxis && !m_pickedAxisLabel.isEmpty()) return m_pickedAxisLabel;
    if (m_hasPickedPlane && !m_pickedPlaneLabel.isEmpty()) return m_pickedPlaneLabel;
    if (m_planeOrAxisIndex == 1) return QStringLiteral("Y Axis");
    if (m_planeOrAxisIndex == 2) return QStringLiteral("Z Axis");
    return QStringLiteral("X Axis");
}

QStringList Pattern3DTool::axisChipLabels() const { return {resolvedPlaneLabel()}; }

QStringList Pattern3DTool::targetChipLabels() const
{
    QStringList out;
    if (!m_document) return out;
    if (m_scope == Model::PatternScope::Features) {
        for (int sid : m_seedFeatureIds) if (const auto* f = m_document->feature(sid)) out.append(f->name());
    } else if (const auto* t = findTargetActiveFeature(m_document.data(), m_targetFeatureId)) {
        out.append(t->name());
    }
    return out;
}

QStringList Pattern3DTool::skipChipLabels() const
{
    QStringList out;
    for (int idx : m_skippedIndices) out.append(QStringLiteral("Skip #%1").arg(idx));
    return out;
}

bool Pattern3DTool::configureFeature(Model::Pattern3DFeature& feat) const
{
    if (!m_document) return false;
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return false;
    feat.setTargetBody(target);
    feat.setMode(m_mode);
    feat.setScope(m_scope);
    feat.setFuseWithParent(m_scope == Model::PatternScope::Features ? true : m_fuseWithParent);
    feat.setSkippedIndices(m_skippedIndices);
    if (m_scope == Model::PatternScope::Features) {
        std::vector<Model::IFeature*> seeds;
        for (int sid : m_seedFeatureIds) if (auto* sf = m_document->feature(sid)) seeds.push_back(sf);
        feat.setSeedFeatures(seeds);
    }
    if (m_mode == Model::Pattern3DMode::Mirror) {
        feat.setMirrorPlane(resolvedMirrorPlane());
    } else if (m_mode == Model::Pattern3DMode::Linear) {
        feat.setLinearDirection(resolvedDirectionAxis());
        feat.setLinearSpacingMm(m_spacingOrAngle);
        feat.setCount(m_count);
        feat.setDirection2Enabled(m_dir2Enabled);
        feat.setLinearDirection2(m_dir2Vec);
        feat.setLinearSpacing2Mm(m_spacing2Mm);
        feat.setCount2(m_count2);
    } else {
        feat.setAxisOrigin(resolvedAxisOrigin());
        feat.setAxisDirection(resolvedDirectionAxis());
        feat.setAxisTopoRef(m_axisTopoRef);
        feat.setCount(m_count);
        feat.setTotalAngleDeg(m_spacingOrAngle);
        feat.setEqualSpacing(m_equalSpacing);
    }
    return true;
}

ValidationSummary Pattern3DTool::validate() const
{
    if (!m_document) return ValidationSummary::error(QStringLiteral("NO_DOC"), QStringLiteral("No active PartDocument."));
    if (!findTargetActiveFeature(m_document.data(), m_targetFeatureId)) {
        return ValidationSummary::error(QStringLiteral("NO_BODY"), QStringLiteral("Pattern 3D requires an active 3D solid body."));
    }
    if (m_scope == Model::PatternScope::Features && m_seedFeatureIds.empty()) {
        return ValidationSummary::error(QStringLiteral("NO_SEEDS"), QStringLiteral("Pick 1 or more features to pattern."));
    }
    if (m_mode == Model::Pattern3DMode::Mirror) {
        if (!m_planeOffsetValid || !std::isfinite(m_planeOffsetMm)) {
            return ValidationSummary::error(QStringLiteral("INVALID_OFFSET"), QStringLiteral("Plane offset must be finite."));
        }
        return ValidationSummary::ok();
    }
    if (!m_countValid || m_count < 2 || m_count > 128) {
        return ValidationSummary::error(QStringLiteral("INVALID_COUNT"), QStringLiteral("Pattern count must be in [2, 128]."));
    }
    if (!m_spacingValid || !std::isfinite(m_spacingOrAngle) || std::abs(m_spacingOrAngle) <= 1e-6) {
        return ValidationSummary::error(QStringLiteral("INVALID_SPACING"), QStringLiteral("Spacing / Angle must be non-zero."));
    }
    if (m_mode == Model::Pattern3DMode::Linear && m_dir2Enabled) {
        if (!m_count2Valid || m_count2 < 1 || m_count2 > 64 || !m_spacing2Valid || std::abs(m_spacing2Mm) <= 1e-6) {
            return ValidationSummary::error(QStringLiteral("INVALID_DIR2"), QStringLiteral("Direction 2 spacing must be non-zero and count in [1, 64]."));
        }
    }
    return ValidationSummary::ok();
}

bool Pattern3DTool::isReadyToPreview() const
{
    const auto s = validate();
    return s.valid && !s.hasErrors();
}

TopoDS_Shape Pattern3DTool::buildPreviewShape(bool& outIsCut) const
{
    outIsCut = false;
    if (!isReadyToPreview()) return TopoDS_Shape();
    Model::Pattern3DFeature prev(-992);
    if (!configureFeature(prev)) return TopoDS_Shape();
    return prev.recompute() ? prev.shape() : TopoDS_Shape();
}

bool Pattern3DTool::replacesTargetBodyInPreview(int* outTargetFeatureId) const
{
    auto* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (outTargetFeatureId) *outTargetFeatureId = target ? target->id() : -1;
    return target != nullptr && m_scope == Model::PatternScope::Features;
}

std::vector<Model::PatternInstanceMarker> Pattern3DTool::previewInstanceMarkers() const
{
    if (!isReadyToPreview() || !m_document) return {};
    auto* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target || !target->hasShape()) return {};
    Model::Pattern3DFeature tmp(-993);
    if (!configureFeature(tmp)) return {};
    return Model::FeaturePatternOps::computeInstanceMarkers(tmp, target->shape());
}

std::unique_ptr<QUndoCommand> Pattern3DTool::commit()
{
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_document) return nullptr;
    auto feat = std::make_unique<Model::Pattern3DFeature>(m_document->nextObjectId());
    if (!m_customName.isEmpty()) feat->setName(m_customName);
    if (!configureFeature(*feat)) return nullptr;
    if (!feat->recompute()) {
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("PATTERN3D_FAILED"), feat->errorMessage()));
        }
        return nullptr;
    }
    return std::make_unique<AddSolidFeatureCommand>(
        m_document.data(), std::move(feat), QStringLiteral("Pattern 3D"));
}

void Pattern3DTool::onCancel()
{
    m_targetFeatureId = -1;
    m_hasPickedPlane = false;
    m_hasPickedAxis = false;
    m_skippedIndices.clear();
    m_seedFeatureIds.clear();
}

QString Pattern3DTool::liveMetricText() const
{
    if (!findTargetActiveFeature(m_document.data(), m_targetFeatureId)) {
        return QStringLiteral("Waiting for an active 3D solid body");
    }
    if (m_mode == Model::Pattern3DMode::Mirror) {
        return QStringLiteral("Mirror across %1 (offset %2 mm)").arg(resolvedPlaneLabel()).arg(m_planeOffsetMm, 0, 'f', 1);
    }
    const QString scopeStr = (m_scope == Model::PatternScope::Features) ? QStringLiteral("Features") : QStringLiteral("Bodies");
    if (m_mode == Model::Pattern3DMode::Linear) {
        return QStringLiteral("Linear [%1] %2%3 (%4 mm, %5) | Skipped: %6")
            .arg(scopeStr).arg(m_count)
            .arg(m_dir2Enabled ? QStringLiteral("×%1").arg(m_count2) : QString())
            .arg(m_spacingOrAngle, 0, 'f', 1).arg(resolvedPlaneLabel()).arg(m_skippedIndices.size());
    }
    const auto ao = resolvedAxisOrigin();
    return QStringLiteral("Circular [%1] ×%2 (%3° %4 around %5 @ %6,%7,%8) | Skip: %9")
        .arg(scopeStr).arg(m_count).arg(m_spacingOrAngle, 0, 'f', 1)
        .arg(m_equalSpacing ? QStringLiteral("Equal") : QStringLiteral("Step"), resolvedPlaneLabel())
        .arg(ao.x(), 0, 'f', 1).arg(ao.y(), 0, 'f', 1).arg(ao.z(), 0, 'f', 1)
        .arg(m_skippedIndices.size());
}

DiagnosticSeverity Pattern3DTool::liveMetricSeverity() const
{
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

std::vector<std::pair<QString, PropertyValue>> Pattern3DTool::syncedCardProperties() const
{
    return {{QStringLiteral("spacingOrAngle"), m_spacingOrAngle}};
}

} // namespace TubeCAD::App
