// libs/TubeCAD.App/tools/solid/SolidSplitBodyTool.cpp
#include "SolidModifyTools.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SplitBodyFeature.h>

#include <cmath>
#include <variant>

namespace TubeCAD::App {

namespace {

void applySplitCommonProps(const QString& key, const PropertyValue& value, int& targetFeatureId, QString& customName)
{
    if (key == QLatin1String("targetFeatureId") || key == QLatin1String("targetBodyFeatureId")) {
        if (const auto* id = std::get_if<int>(&value)) targetFeatureId = *id;
    } else if (key == QLatin1String("name")) {
        if (const auto* s = std::get_if<QString>(&value)) customName = s->trimmed();
    }
}

QString formatRefPlaneLabel(const Model::ReferencePlane& rp)
{
    if (rp.isDefault) {
        if (rp.id == -1 || rp.name.compare(QLatin1String("Front"), Qt::CaseInsensitive) == 0) return QStringLiteral("Front Plane (XY)");
        if (rp.id == -2 || rp.name.compare(QLatin1String("Top"), Qt::CaseInsensitive) == 0) return QStringLiteral("Top Plane (XZ)");
        if (rp.id == -3 || rp.name.compare(QLatin1String("Right"), Qt::CaseInsensitive) == 0) return QStringLiteral("Right Plane (YZ)");
    }
    return rp.name.trimmed().isEmpty() ? QStringLiteral("Plane %1").arg(rp.id) : rp.name;
}

QString compactPlaneToken(QString str)
{
    str.remove(QStringLiteral("Plane"), Qt::CaseInsensitive);
    return str.simplified();
}

} // namespace

SplitBodyTool::SplitBodyTool(Model::PartDocument* document)
    : m_document(document)
{
    populatePlaneOptions();
}

void SplitBodyTool::populatePlaneOptions()
{
    m_planeOptions.clear();
    if (m_document) {
        for (const auto& rp : m_document->referencePlanes()) {
            m_planeOptions.push_back({rp.id, formatRefPlaneLabel(rp), rp.name, rp.plane});
        }
    }
    if (m_planeOptions.empty()) {
        m_planeOptions.push_back({-1, QStringLiteral("Front Plane (XY)"), QStringLiteral("Front"), Geometry::Plane::XY()});
        m_planeOptions.push_back({-2, QStringLiteral("Top Plane (XZ)"), QStringLiteral("Top"), Geometry::Plane::XZ()});
        m_planeOptions.push_back({-3, QStringLiteral("Right Plane (YZ)"), QStringLiteral("Right"), Geometry::Plane::YZ()});
    }
    int defaultIdx = 0;
    for (size_t i = 0; i < m_planeOptions.size(); ++i) {
        if (m_planeOptions[i].id == -3 ||
            m_planeOptions[i].rawName.compare(QLatin1String("Right"), Qt::CaseInsensitive) == 0) {
            defaultIdx = static_cast<int>(i);
            break;
        }
    }
    m_planeIndex = defaultIdx;
}

bool SplitBodyTool::resolveSplitPlane(Geometry::Plane& outPlane) const
{
    if (m_planeIndex < 0 || m_planeIndex >= static_cast<int>(m_planeOptions.size())) return false;
    const Geometry::Plane& base = m_planeOptions[static_cast<size_t>(m_planeIndex)].plane;
    const Geometry::Vector3 n = base.normal();
    if (n.length() <= 1e-9 || !std::isfinite(m_planeOffsetMm)) return false;
    const Geometry::Vector3 nHat = n.normalized();
    outPlane = Geometry::Plane(base.origin() + nHat * m_planeOffsetMm, nHat, base.xAxis());
    return true;
}

QStringList SplitBodyTool::planeChoiceLabels() const
{
    QStringList labels;
    for (const auto& opt : m_planeOptions) labels.append(opt.label);
    return labels;
}

CommandDescriptor SplitBodyTool::descriptor() const
{
    return {QStringLiteral("part.split_body"), QStringLiteral("Split Body"),
            WorkflowTab::Solid3D, QStringLiteral("Modify"), QStringLiteral("split_body"),
            QString(), QStringLiteral("Split an active solid body into 2 active clamp halves with optional gap"), false};
}

PropertySchema SplitBodyTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(SegmentedToggleField{QStringLiteral("planeChoice"), QStringLiteral("Split Plane"), planeChoiceLabels(), m_planeIndex});
    schema.addField(NumericExprField{QStringLiteral("planeOffsetMm"), QStringLiteral("Plane Offset"), QStringLiteral("mm"), -100000.0, 100000.0, 1.0, m_planeOffsetMm});
    schema.addField(NumericExprField{QStringLiteral("clampGapMm"), QStringLiteral("Clamp Gap"), QStringLiteral("mm"), 0.0, 100.0, 0.5, m_clampGapMm});
    schema.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Split Body"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void SplitBodyTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    populatePlaneOptions();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Split Body: choose split plane, offset, and clamp gap (mm), then click OK"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SplitBodyTool::onEntityPicked(const PickHit& hit)
{
    if (hit.entityId >= 0 && m_document && m_document->feature(hit.entityId) != nullptr) m_targetFeatureId = hit.entityId;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SplitBodyTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("planeChoice")) {
        if (const auto* idx = std::get_if<int>(&value)) {
            if (*idx >= 0 && *idx < static_cast<int>(m_planeOptions.size())) m_planeIndex = *idx;
        } else if (const auto* s = std::get_if<QString>(&value)) {
            const QString norm = s->trimmed();
            const QString normCompact = compactPlaneToken(norm);
            int matched = -1;
            for (size_t i = 0; i < m_planeOptions.size(); ++i) {
                const auto& opt = m_planeOptions[i];
                if (opt.label.compare(norm, Qt::CaseInsensitive) == 0 ||
                    opt.rawName.compare(norm, Qt::CaseInsensitive) == 0 ||
                    compactPlaneToken(opt.label).compare(normCompact, Qt::CaseInsensitive) == 0) {
                    matched = static_cast<int>(i);
                    break;
                }
            }
            if (matched < 0) {
                for (size_t i = 0; i < m_planeOptions.size(); ++i) {
                    if (m_planeOptions[i].label.contains(norm, Qt::CaseInsensitive)) { matched = static_cast<int>(i); break; }
                }
            }
            if (matched >= 0) m_planeIndex = matched;
        }
    } else if (key == QLatin1String("planeId")) {
        if (const auto* pid = std::get_if<int>(&value)) {
            for (size_t i = 0; i < m_planeOptions.size(); ++i) {
                if (m_planeOptions[i].id == *pid) { m_planeIndex = static_cast<int>(i); break; }
            }
        }
    } else if (key == QLatin1String("planeOffsetMm")) {
        m_planeOffsetMm = parseNumericProperty(value, QStringLiteral("mm"), m_planeOffsetValid);
    } else if (key == QLatin1String("clampGapMm")) {
        m_clampGapMm = parseNumericProperty(value, QStringLiteral("mm"), m_clampGapValid);
    } else {
        applySplitCommonProps(key, value, m_targetFeatureId, m_customName);
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary SplitBodyTool::validate() const
{
    if (!m_document) return ValidationSummary::error(QStringLiteral("NO_DOC"), QStringLiteral("No active PartDocument is attached."));
    if (!findTargetActiveFeature(m_document.data(), m_targetFeatureId)) {
        return ValidationSummary::error(QStringLiteral("NO_BODY"), QStringLiteral("Split Body requires an active 3D solid body."));
    }
    if (!m_planeOffsetValid || !std::isfinite(m_planeOffsetMm)) {
        return ValidationSummary::error(QStringLiteral("INVALID_PLANE_OFFSET"), QStringLiteral("Plane offset must be a finite length (mm)."));
    }
    if (!m_clampGapValid || !std::isfinite(m_clampGapMm) || m_clampGapMm < 0.0) {
        return ValidationSummary::error(QStringLiteral("INVALID_CLAMP_GAP"), QStringLiteral("Clamp gap must be >= 0.0 mm."));
    }
    Geometry::Plane plane;
    if (!resolveSplitPlane(plane)) {
        return ValidationSummary::error(QStringLiteral("INVALID_PLANE"), QStringLiteral("Select a valid split reference plane."));
    }
    return ValidationSummary::ok();
}

bool SplitBodyTool::isReadyToPreview() const
{
    const auto s = validate();
    return s.valid && !s.hasErrors();
}

TopoDS_Shape SplitBodyTool::buildPreviewShape(bool& outIsCut) const
{
    outIsCut = false;
    if (!isReadyToPreview() || !m_document) return TopoDS_Shape();
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    Geometry::Plane splitPlane;
    if (!target || !resolveSplitPlane(splitPlane)) return TopoDS_Shape();
    Model::SplitBodyFeature prev(-992);
    prev.setTargetBody(target);
    prev.setSplitPlane(splitPlane);
    prev.setClampGapMm(m_clampGapMm);
    return prev.recompute() ? prev.shape() : TopoDS_Shape();
}

bool SplitBodyTool::replacesTargetBodyInPreview(int* outTargetFeatureId) const
{
    auto* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (outTargetFeatureId) *outTargetFeatureId = target ? target->id() : -1;
    return target != nullptr;
}

void SplitBodyTool::setCustomSplitPlane(const Geometry::Plane& plane, const QString& label)
{
    const QString lbl = label.trimmed().isEmpty() ? QStringLiteral("Picked Split Plane") : label.trimmed();
    if (!m_planeOptions.empty() && m_planeOptions.back().id == 99999) {
        m_planeOptions.back() = {99999, lbl, lbl, plane};
    } else {
        m_planeOptions.push_back({99999, lbl, lbl, plane});
    }
    m_planeIndex = static_cast<int>(m_planeOptions.size()) - 1;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

std::unique_ptr<QUndoCommand> SplitBodyTool::commit()
{
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_document) return nullptr;
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    Geometry::Plane splitPlane;
    if (!target || !resolveSplitPlane(splitPlane)) return nullptr;

    auto feat = std::make_unique<Model::SplitBodyFeature>(m_document->nextObjectId());
    if (!m_customName.isEmpty()) feat->setName(m_customName);
    feat->setTargetBody(target);
    feat->setSplitPlane(splitPlane);
    feat->setClampGapMm(m_clampGapMm);
    if (!feat->recompute()) {
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("SPLIT_BODY_FAILED"), feat->errorMessage()));
        return nullptr;
    }
    return std::make_unique<AddSolidFeatureCommand>(m_document.data(), std::move(feat), QStringLiteral("Split Body"));
}

void SplitBodyTool::onCancel() { m_targetFeatureId = -1; }

QString SplitBodyTool::liveMetricText() const
{
    if (!findTargetActiveFeature(m_document.data(), m_targetFeatureId))
        return QStringLiteral("Waiting for an active 3D solid body | Clamp Gap: %1 mm").arg(m_clampGapMm, 0, 'f', 1);
    return QStringLiteral("Split into 2 active bodies | Clamp Gap: %1 mm").arg(m_clampGapMm, 0, 'f', 1);
}

DiagnosticSeverity SplitBodyTool::liveMetricSeverity() const
{
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

} // namespace TubeCAD::App
