// libs/TubeCAD.App/tools/solid/MoveCopyBodyTool.cpp
#include "MoveCopyBodyTool.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/TransformBodyFeature.h>

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>

#include <algorithm>
#include <cmath>
#include <variant>

namespace TubeCAD::App {

TransformBodyTool::TransformBodyTool(Model::PartDocument* document)
    : m_document(document)
{
}

CommandDescriptor TransformBodyTool::descriptor() const
{
    return {QStringLiteral("part.transform_body"), QStringLiteral("Move / Copy Body"),
            WorkflowTab::Solid3D, QStringLiteral("Modify"), QStringLiteral("move_body"),
            QString(), QStringLiteral("Translate, rotate, copy, or mate-align an active 3D solid body"), false};
}

PropertySchema TransformBodyTool::propertySchema() const
{
    PropertySchema schema;
    const QString t1 = QStringLiteral("Transform");
    const QString t2 = QStringLiteral("Align & Copy");

    schema.addField(SegmentedToggleField{
        QStringLiteral("mode"), QStringLiteral("Transform Mode"),
        {QStringLiteral("Free Drag / XYZ"), QStringLiteral("Point-to-Point"), QStringLiteral("Face Mate Align")},
        m_mode, t1});
    schema.addField(PickSlotField{QStringLiteral("targetBody"), QStringLiteral("Body to Move / Copy"), 0U, 0, 1, false, t1});
    schema.addField(NumericExprField{QStringLiteral("dxMm"), QStringLiteral("Move X"), QStringLiteral("mm"), -1e6, 1e6, 1.0, m_dxMm, t1});
    schema.addField(NumericExprField{QStringLiteral("dyMm"), QStringLiteral("Move Y"), QStringLiteral("mm"), -1e6, 1e6, 1.0, m_dyMm, t1});
    schema.addField(NumericExprField{QStringLiteral("dzMm"), QStringLiteral("Move Z"), QStringLiteral("mm"), -1e6, 1e6, 1.0, m_dzMm, t1});
    schema.addField(NumericExprField{QStringLiteral("rxDeg"), QStringLiteral("Rotate X"), QStringLiteral("deg"), -360.0, 360.0, 5.0, m_rxDeg, t1});
    schema.addField(NumericExprField{QStringLiteral("ryDeg"), QStringLiteral("Rotate Y"), QStringLiteral("deg"), -360.0, 360.0, 5.0, m_ryDeg, t1});
    schema.addField(NumericExprField{QStringLiteral("rzDeg"), QStringLiteral("Rotate Z"), QStringLiteral("deg"), -360.0, 360.0, 5.0, m_rzDeg, t1});

    schema.addField(CheckboxField{QStringLiteral("createCopy"), QStringLiteral("Copy Body (Keep Original)"), m_createCopy, t2});
    schema.addField(NumericExprField{QStringLiteral("copyCount"), QStringLiteral("Copy Count"), QString(), 1.0, 64.0, 1.0, static_cast<double>(m_copyCount), t2});
    schema.addField(PickSlotField{QStringLiteral("fromRef"), QStringLiteral("From Point / Source Face"), 0U, 0, 1, true, t2});
    schema.addField(PickSlotField{QStringLiteral("toRef"), QStringLiteral("To Point / Target Face"), 0U, 0, 1, false, t2});
    schema.addField(CheckboxField{QStringLiteral("alignFlipNormal"), QStringLiteral("Flip Mate Normal (Opposing)"), m_alignFlipNormal, t2});

    schema.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Move / Copy"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void TransformBodyTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Move / Copy Body: drag RGB 3D Triad arrows/rings, enter XYZ/deg, or pick Point-to-Point / Face Mate, then click OK"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void TransformBodyTool::onEntityPicked(const PickHit& hit)
{
    if (hit.entityId >= 0 && m_document && m_document->feature(hit.entityId) != nullptr) {
        m_targetFeatureId = hit.entityId;
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void TransformBodyTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("dxMm")) m_dxMm = parseNumericProperty(value, QStringLiteral("mm"), m_validFlags[0]);
    else if (key == QLatin1String("dyMm")) m_dyMm = parseNumericProperty(value, QStringLiteral("mm"), m_validFlags[1]);
    else if (key == QLatin1String("dzMm")) m_dzMm = parseNumericProperty(value, QStringLiteral("mm"), m_validFlags[2]);
    else if (key == QLatin1String("rxDeg")) m_rxDeg = parseNumericProperty(value, QStringLiteral("deg"), m_validFlags[3]);
    else if (key == QLatin1String("ryDeg")) m_ryDeg = parseNumericProperty(value, QStringLiteral("deg"), m_validFlags[4]);
    else if (key == QLatin1String("rzDeg")) m_rzDeg = parseNumericProperty(value, QStringLiteral("deg"), m_validFlags[5]);
    else if (key == QLatin1String("mode")) {
        if (const auto* i = std::get_if<int>(&value)) m_mode = std::clamp(*i, 0, 2);
        else if (const auto* s = std::get_if<QString>(&value)) {
            if (s->contains(QLatin1String("Point"), Qt::CaseInsensitive)) m_mode = 1;
            else if (s->contains(QLatin1String("Face"), Qt::CaseInsensitive) || s->contains(QLatin1String("Mate"), Qt::CaseInsensitive)) m_mode = 2;
            else m_mode = 0;
        }
        m_activeSlot = (m_mode == 0) ? 0 : 1;
    } else if (key == QLatin1String("createCopy")) {
        if (const auto* b = std::get_if<bool>(&value)) m_createCopy = *b;
    } else if (key == QLatin1String("copyCount")) {
        if (const auto* i = std::get_if<int>(&value)) { m_copyCount = std::clamp(*i, 1, 64); m_copyCountValid = (*i >= 1 && *i <= 64); }
        else {
            bool ok = false;
            const double raw = parseNumericProperty(value, QString(), ok);
            const int rounded = static_cast<int>(std::lround(raw));
            m_copyCountValid = ok && std::isfinite(raw) && rounded >= 1 && rounded <= 64;
            if (m_copyCountValid) m_copyCount = rounded;
        }
    } else if (key == QLatin1String("alignFlipNormal")) {
        if (const auto* b = std::get_if<bool>(&value)) m_alignFlipNormal = *b;
    } else if (key == QLatin1String("targetFeatureId") || key == QLatin1String("targetBodyFeatureId")) {
        if (const auto* id = std::get_if<int>(&value)) m_targetFeatureId = *id;
    } else if (key == QLatin1String("name")) {
        if (const auto* s = std::get_if<QString>(&value)) m_customName = s->trimmed();
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void TransformBodyTool::setTriadDelta(double dx, double dy, double dz, double rx, double ry, double rz)
{
    m_dxMm = dx; m_dyMm = dy; m_dzMm = dz;
    m_rxDeg = rx; m_ryDeg = ry; m_rzDeg = rz;
    for (bool& v : m_validFlags) v = true;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void TransformBodyTool::setFromPoint(const Geometry::Point3& pt, const QString& label)
{
    m_fromPoint = pt; m_hasFromPoint = true; m_fromLabel = label; m_mode = 1; m_activeSlot = 2;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void TransformBodyTool::setToPoint(const Geometry::Point3& pt, const QString& label)
{
    m_toPoint = pt; m_hasToPoint = true; m_toLabel = label; m_mode = 1;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void TransformBodyTool::setFromFacePlane(const Geometry::Plane& pl, const QString& label)
{
    m_fromPlane = pl; m_hasFromPlane = true; m_fromLabel = label; m_mode = 2; m_activeSlot = 2;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void TransformBodyTool::setToFacePlane(const Geometry::Plane& pl, const QString& label)
{
    m_toPlane = pl; m_hasToPlane = true; m_toLabel = label; m_mode = 2;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

bool TransformBodyTool::bodyCenterWorld(Eigen::Vector3d& outCenter) const
{
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target || !target->hasShape()) return false;
    try {
        GProp_GProps props;
        BRepGProp::VolumeProperties(target->shape(), props);
        const gp_Pnt cm = props.CentreOfMass();
        outCenter = Eigen::Vector3d(cm.X() + m_dxMm, cm.Y() + m_dyMm, cm.Z() + m_dzMm);
        if (m_mode == 1 && m_hasFromPoint && m_hasToPoint) {
            outCenter += Eigen::Vector3d(m_toPoint.x() - m_fromPoint.x(),
                                         m_toPoint.y() - m_fromPoint.y(),
                                         m_toPoint.z() - m_fromPoint.z());
        }
        return outCenter.allFinite();
    } catch (const Standard_Failure&) {
        return false;
    }
}

QStringList TransformBodyTool::bodyChipLabels() const
{
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    return target ? QStringList{target->name()} : QStringList{};
}

QStringList TransformBodyTool::fromChipLabels() const
{
    if ((m_mode == 1 && m_hasFromPoint) || (m_mode == 2 && m_hasFromPlane)) {
        return {m_fromLabel.isEmpty() ? QStringLiteral("From Ref") : m_fromLabel};
    }
    return {};
}

QStringList TransformBodyTool::toChipLabels() const
{
    if ((m_mode == 1 && m_hasToPoint) || (m_mode == 2 && m_hasToPlane)) {
        return {m_toLabel.isEmpty() ? QStringLiteral("To Ref") : m_toLabel};
    }
    return {};
}

bool TransformBodyTool::removeChipAt(int slotIndex, int chipIndex)
{
    if (chipIndex != 0) return false;
    if (slotIndex == 0 && m_targetFeatureId >= 0) { m_targetFeatureId = -1; }
    else if (slotIndex == 1 && (m_hasFromPoint || m_hasFromPlane)) { m_hasFromPoint = m_hasFromPlane = false; m_fromLabel.clear(); }
    else if (slotIndex == 2 && (m_hasToPoint || m_hasToPlane)) { m_hasToPoint = m_hasToPlane = false; m_toLabel.clear(); }
    else return false;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    return true;
}

ValidationSummary TransformBodyTool::validate() const
{
    if (!m_document) return ValidationSummary::error(QStringLiteral("NO_DOC"), QStringLiteral("No active PartDocument is attached."));
    if (!findTargetActiveFeature(m_document.data(), m_targetFeatureId)) {
        return ValidationSummary::error(QStringLiteral("NO_BODY"), QStringLiteral("Move / Copy Body requires an active 3D solid body."));
    }
    if (!m_copyCountValid) {
        return ValidationSummary::error(QStringLiteral("INVALID_COPY_COUNT"), QStringLiteral("Copy Count must be an integer in [1, 64]."));
    }
    for (bool ok : m_validFlags) {
        if (!ok) return ValidationSummary::error(QStringLiteral("INVALID_TRANSFORM"), QStringLiteral("Translation and rotation inputs must be finite numbers."));
    }
    if (m_mode == 1) {
        if (!m_hasFromPoint || !m_hasToPoint) {
            return ValidationSummary::error(QStringLiteral("NEED_POINTS"), QStringLiteral("Pick both From Point and To Point in 3D viewport."));
        }
        return ValidationSummary::ok();
    }
    if (m_mode == 2) {
        if (!m_hasFromPlane || !m_hasToPlane) {
            return ValidationSummary::error(QStringLiteral("NEED_FACES"), QStringLiteral("Pick both Source Face and Target Face for Face Mate Align."));
        }
        return ValidationSummary::ok();
    }
    const double mag = std::abs(m_dxMm) + std::abs(m_dyMm) + std::abs(m_dzMm)
                     + std::abs(m_rxDeg) + std::abs(m_ryDeg) + std::abs(m_rzDeg);
    if (mag <= 1e-9) {
        return ValidationSummary::error(QStringLiteral("ZERO_TRANSFORM"), QStringLiteral("Drag the 3D Triad or enter a non-zero translation (mm) / rotation (deg)."));
    }
    return ValidationSummary::ok();
}

bool TransformBodyTool::isReadyToPreview() const
{
    const auto s = validate();
    return s.valid && !s.hasErrors();
}

void TransformBodyTool::populateFeatureParams(Model::TransformBodyFeature& feat, Model::IFeature* target) const
{
    feat.setTargetBody(target);
    feat.setTranslationMm(Geometry::Vector3(m_dxMm, m_dyMm, m_dzMm));
    feat.setRotationEulerDeg(Geometry::Vector3(m_rxDeg, m_ryDeg, m_rzDeg));
    feat.setCreateCopy(m_createCopy);
    feat.setCopyCount(m_copyCount);
    if (m_mode == 1 && m_hasFromPoint && m_hasToPoint) {
        feat.setPointToPointEnabled(true);
        feat.setPointToPoint(m_fromPoint, m_toPoint);
    }
    if (m_mode == 2 && m_hasFromPlane && m_hasToPlane) {
        feat.setAlignEnabled(true);
        feat.setAlignFlipNormal(m_alignFlipNormal);
        feat.setAlignPlanes(m_fromPlane, m_toPlane);
    }
}

TopoDS_Shape TransformBodyTool::buildPreviewShape(bool& outIsCut) const
{
    outIsCut = false;
    if (!isReadyToPreview() || !m_document) return TopoDS_Shape();
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return TopoDS_Shape();
    Model::TransformBodyFeature prev(-991);
    populateFeatureParams(prev, target);
    return prev.recompute() ? prev.shape() : TopoDS_Shape();
}

bool TransformBodyTool::replacesTargetBodyInPreview(int* outTargetFeatureId) const
{
    if (m_createCopy) return false;
    auto* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (outTargetFeatureId) *outTargetFeatureId = target ? target->id() : -1;
    return target != nullptr;
}

std::unique_ptr<QUndoCommand> TransformBodyTool::commit()
{
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_document) return nullptr;
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return nullptr;

    auto feat = std::make_unique<Model::TransformBodyFeature>(m_document->nextObjectId());
    if (!m_customName.isEmpty()) feat->setName(m_customName);
    populateFeatureParams(*feat, target);
    if (!feat->recompute()) {
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("TRANSFORM_FAILED"), feat->errorMessage()));
        }
        return nullptr;
    }
    const QString label = m_createCopy
        ? QStringLiteral("Copy Body (%1x)").arg(m_copyCount)
        : QStringLiteral("Move Body");
    return std::make_unique<AddSolidFeatureCommand>(m_document.data(), std::move(feat), label);
}

void TransformBodyTool::onCancel()
{
    m_targetFeatureId = -1;
    m_hasFromPoint = m_hasToPoint = false;
    m_hasFromPlane = m_hasToPlane = false;
}

QString TransformBodyTool::liveMetricText() const
{
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_targetFeatureId);
    if (!target) return QStringLiteral("Waiting for an active 3D solid body");
    const QString op = m_createCopy ? QStringLiteral("Copy ×%1").arg(m_copyCount) : QStringLiteral("Move");
    if (m_mode == 1 && m_hasFromPoint && m_hasToPoint) {
        const double dx = m_toPoint.x() - m_fromPoint.x() + m_dxMm;
        const double dy = m_toPoint.y() - m_fromPoint.y() + m_dyMm;
        const double dz = m_toPoint.z() - m_fromPoint.z() + m_dzMm;
        return QStringLiteral("%1 Pt→Pt Δ(%2, %3, %4) mm on %5")
            .arg(op).arg(dx, 0, 'f', 1).arg(dy, 0, 'f', 1).arg(dz, 0, 'f', 1).arg(target->name());
    }
    if (m_mode == 2 && m_hasFromPlane && m_hasToPlane) {
        return QStringLiteral("%1 Face Mate (%2) on %3")
            .arg(op, m_alignFlipNormal ? QStringLiteral("Opposing") : QStringLiteral("Coplanar"), target->name());
    }
    return QStringLiteral("%1 (%2, %3, %4) mm | Rot (%5, %6, %7)° on %8")
        .arg(op)
        .arg(m_dxMm, 0, 'f', 1).arg(m_dyMm, 0, 'f', 1).arg(m_dzMm, 0, 'f', 1)
        .arg(m_rxDeg, 0, 'f', 0).arg(m_ryDeg, 0, 'f', 0).arg(m_rzDeg, 0, 'f', 0)
        .arg(target->name());
}

DiagnosticSeverity TransformBodyTool::liveMetricSeverity() const
{
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

} // namespace TubeCAD::App
