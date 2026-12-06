// libs/TubeCAD.App/tools/solid/RevolveTool.cpp
#include "RevolveTool.h"

#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Features/ExtrudeDraftAndThinOps.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <gp_Ax1.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <variant>

namespace TubeCAD::App {

namespace {

bool axisCrossesClosedProfilesInterior(
    const Model::Sketch& sketch,
    const std::vector<int>& selectedProfileIndices,
    const Eigen::Vector3d& axisOrigin3D,
    const Eigen::Vector3d& axisDir3D)
{
    const auto& pl = sketch.plane();
    const Eigen::Vector3d pn(pl.normal().x(), pl.normal().y(), pl.normal().z());
    const Eigen::Vector3d po(pl.origin().x(), pl.origin().y(), pl.origin().z());
    if (pn.norm() <= 1e-9 || axisDir3D.norm() <= 1e-9) return false;
    const Eigen::Vector3d nHat = pn.normalized();
    const Eigen::Vector3d dHat = axisDir3D.normalized();

    // Only coplanar axes can bisect the 2D profile in-plane
    if (std::abs((axisOrigin3D - po).dot(nHat)) > 1e-3 || std::abs(dHat.dot(nHat)) > 1e-3) {
        return false;
    }

    const auto [u0, v0] = pl.toLocal2D(Geometry::Point3(axisOrigin3D.x(), axisOrigin3D.y(), axisOrigin3D.z()));
    const Eigen::Vector3d p1 = axisOrigin3D + dHat * 100.0;
    const auto [u1, v1] = pl.toLocal2D(Geometry::Point3(p1.x(), p1.y(), p1.z()));
    const Eigen::Vector2d a0(u0, v0);
    const Eigen::Vector2d dir2D = Eigen::Vector2d(u1 - u0, v1 - v0);
    if (dir2D.norm() <= 1e-6) return false;
    const Eigen::Vector2d perp2D(-dir2D.y() / dir2D.norm(), dir2D.x() / dir2D.norm());

    const auto profiles = sketch.closedProfiles();
    for (size_t idx = 0; idx < profiles.size(); ++idx) {
        if (!selectedProfileIndices.empty() &&
            std::find(selectedProfileIndices.begin(), selectedProfileIndices.end(), static_cast<int>(idx)) == selectedProfileIndices.end()) {
            continue;
        }
        double minSigned = std::numeric_limits<double>::infinity();
        double maxSigned = -std::numeric_limits<double>::infinity();
        for (const auto& pt : profiles[idx].outerPolygon2D) {
            const double sd = (pt - a0).dot(perp2D);
            minSigned = std::min(minSigned, sd);
            maxSigned = std::max(maxSigned, sd);
        }
        if (minSigned < -1e-3 && maxSigned > 1e-3) {
            return true;
        }
    }
    return false;
}

} // namespace

RevolveTool::RevolveTool(Model::PartDocument* document)
    : m_document(document)
{
}

CommandDescriptor RevolveTool::descriptor() const
{
    CommandDescriptor desc;
    desc.id = QStringLiteral("part.revolve");
    desc.label = QStringLiteral("Revolve");
    desc.tab = WorkflowTab::Solid3D;
    desc.ribbonGroup = QStringLiteral("Create");
    desc.iconPath = QStringLiteral("revolve");
    desc.tooltip = QStringLiteral("Boss or Cut Revolve around Auto Centerline, Sketch Y/X, Sketch Line, or Picked 3D Axis");
    desc.requiresSketchMode = false;
    return desc;
}

PropertySchema RevolveTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(SegmentedToggleField{
        QStringLiteral("mode"),
        QStringLiteral("Operation"),
        {QStringLiteral("Boss Revolve"), QStringLiteral("Cut Revolve")},
        m_isCut ? 1 : 0
    });
    schema.addField(SegmentedToggleField{
        QStringLiteral("axis"),
        QStringLiteral("Axis of Revolution"),
        {QStringLiteral("Auto CLine"), QStringLiteral("Sketch Y"), QStringLiteral("Sketch X"), QStringLiteral("Picked Axis")},
        m_axisMode
    });
    schema.addField(SegmentedToggleField{
        QStringLiteral("dirMode"),
        QStringLiteral("Direction"),
        {QStringLiteral("Blind"), QStringLiteral("Mid-Plane")},
        m_midPlane ? 1 : 0
    });
    schema.addField(NumericExprField{
        QStringLiteral("angle"), QStringLiteral("Angle"),
        QStringLiteral("deg"), 0.1, 360.0, 15.0, m_angleDeg});
    schema.addField(NumericExprField{
        QStringLiteral("angle2"), QStringLiteral("Angle 2"),
        QStringLiteral("deg"), 0.0, 359.9, 15.0, m_angle2Deg});
    schema.addField(CheckboxField{
        QStringLiteral("reverse"), QStringLiteral("Reverse Direction"), m_reverseDir});
    if (!m_isCut) {
        schema.addField(CheckboxField{QStringLiteral("thinEnabled"), QStringLiteral("Thin Feature"), m_thinEnabled});
        schema.addField(SegmentedToggleField{QStringLiteral("thinMode"), QStringLiteral("Thin Mode"),
            {QStringLiteral("One-Dir"), QStringLiteral("Mid-Plane"), QStringLiteral("Two-Dir")}, std::clamp(m_thinMode, 0, 2)});
        schema.addField(NumericExprField{QStringLiteral("thinThicknessMm"), QStringLiteral("Wall T1"),
            QStringLiteral("mm"), 0.1, 500.0, 0.5, m_thinThicknessMm});
        schema.addField(NumericExprField{QStringLiteral("thinThickness2Mm"), QStringLiteral("Wall T2"),
            QStringLiteral("mm"), 0.1, 500.0, 0.5, m_thinThickness2Mm});
        schema.addField(CheckboxField{QStringLiteral("mergeResult"), QStringLiteral("Merge Result"), m_mergeResult});
    }
    schema.addField(PickSlotField{
        QStringLiteral("pickAxisOrContour"),
        QStringLiteral("Click Sketch Line / 3D Edge Axis"),
        0U, m_hasCustomAxis ? 1 : 0, 16, false
    });
    schema.addField(LiveMetricBanner{
        QStringLiteral("status"),
        QStringLiteral("Revolve"),
        liveMetricSeverity(),
        liveMetricText()
    });
    return schema;
}

void RevolveTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (!m_isCut && m_document) {
        Model::Sketch* sk = findTargetSketchAllowOpen(m_document.data(), m_selectedSketchId);
        if (sk && !sk->isClosed() && Model::ExtrudeDraftAndThinOps::sketchHasOpenGeometry(*sk)) {
            m_thinEnabled = true; m_thinMode = 1; m_thinThicknessMm = 2.0;
        } else {
            m_thinEnabled = false;
        }
    }
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Revolve: click any Sketch Line or 3D Edge in the viewport to set Picked Axis."));
    }
    if (m_ctx.setValidationSummary) {
        m_ctx.setValidationSummary(validate());
    }
}

void RevolveTool::onEntityPicked(const PickHit& hit)
{
    if (hit.entityId >= 0 && m_document) {
        for (auto* sketch : m_document->sketches()) {
            if (sketch && sketch->id() == hit.entityId) {
                if (m_selectedSketchId != hit.entityId && m_pickedSketchLineId >= 0) {
                    m_pickedSketchLineId = -1;
                    m_hasCustomAxis = false;
                    m_customAxisLabel.clear();
                }
                m_selectedSketchId = hit.entityId;
                break;
            }
        }
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void RevolveTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("mode")) {
        if (const auto* idx = std::get_if<int>(&value)) m_isCut = (*idx == 1);
        else if (const auto* s = std::get_if<QString>(&value)) m_isCut = s->contains(QLatin1String("Cut"), Qt::CaseInsensitive);
    } else if (key == QLatin1String("axis")) {
        if (const auto* idx = std::get_if<int>(&value)) {
            m_axisMode = std::clamp(*idx, 0, 3);
        } else if (const auto* text = std::get_if<QString>(&value)) {
            if (text->contains(QLatin1String("Auto"), Qt::CaseInsensitive)) m_axisMode = 0;
            else if (text->contains(QLatin1Char('Y'), Qt::CaseInsensitive)) m_axisMode = 1;
            else if (text->contains(QLatin1Char('X'), Qt::CaseInsensitive)) m_axisMode = 2;
            else m_axisMode = 3;
        }
    } else if (key == QLatin1String("dirMode")) {
        if (const auto* idx = std::get_if<int>(&value)) m_midPlane = (*idx == 1);
        else if (const auto* s = std::get_if<QString>(&value)) m_midPlane = s->contains(QLatin1String("Mid"), Qt::CaseInsensitive);
    } else if (key == QLatin1String("reverse")) {
        if (const auto* b = std::get_if<bool>(&value)) m_reverseDir = *b;
    } else if (key == QLatin1String("angle")) {
        m_angleDeg = parseNumericProperty(value, QStringLiteral("deg"), m_angleValid);
    } else if (key == QLatin1String("angle2")) {
        m_angle2Deg = parseNumericProperty(value, QStringLiteral("deg"), m_angle2Valid);
    } else if (key == QLatin1String("thinEnabled")) {
        if (const auto* b = std::get_if<bool>(&value)) m_thinEnabled = *b;
    } else if (key == QLatin1String("thinMode")) {
        if (const auto* idx = std::get_if<int>(&value)) m_thinMode = std::clamp(*idx, 0, 2);
    } else if (key == QLatin1String("thinThicknessMm")) {
        m_thinThicknessMm = parseNumericProperty(value, QStringLiteral("mm"), m_thin1Valid);
    } else if (key == QLatin1String("thinThickness2Mm")) {
        m_thinThickness2Mm = parseNumericProperty(value, QStringLiteral("mm"), m_thin2Valid);
    } else if (key == QLatin1String("mergeResult")) {
        if (const auto* b = std::get_if<bool>(&value)) m_mergeResult = *b;
    } else if (key == QLatin1String("sketchId")) {
        if (const auto* id = std::get_if<int>(&value)) {
            if (m_selectedSketchId != *id && m_pickedSketchLineId >= 0) {
                m_pickedSketchLineId = -1;
                m_hasCustomAxis = false;
                m_customAxisLabel.clear();
            }
            m_selectedSketchId = *id;
        }
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void RevolveTool::setCustomAxis3D(const Eigen::Vector3d& origin, const Eigen::Vector3d& dir, const QString& label)
{
    if (!origin.allFinite() || !dir.allFinite() || dir.norm() <= 1e-6) return;
    m_customAxisOrigin = origin;
    m_customAxisDir = dir.normalized();
    m_hasCustomAxis = true;
    m_pickedSketchLineId = -1;
    m_customAxisLabel = label;
    m_axisMode = 3;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

bool RevolveTool::pickSketchLineAxis(const Model::Sketch& sketch, int sketchLineId)
{
    gp_Ax1 ax;
    if (!Model::RevolveFeature::resolveSketchLineAxis(sketch, sketchLineId, ax)) {
        return false;
    }
    m_selectedSketchId = sketch.id();
    setCustomAxis3D(
        Eigen::Vector3d(ax.Location().X(), ax.Location().Y(), ax.Location().Z()),
        Eigen::Vector3d(ax.Direction().X(), ax.Direction().Y(), ax.Direction().Z()),
        QStringLiteral("Sketch Line #%1").arg(sketchLineId));
    m_pickedSketchLineId = sketchLineId;
    return true;
}

bool RevolveTool::customAxis3D(Eigen::Vector3d& outOrigin, Eigen::Vector3d& outDir) const
{
    if (!m_hasCustomAxis) return false;
    outOrigin = m_customAxisOrigin;
    outDir = m_customAxisDir;
    return true;
}

void RevolveTool::toggleSelectedContourIndex(int profileIdx)
{
    if (profileIdx < 0) return;
    auto it = std::find(m_selectedContourIndices.begin(), m_selectedContourIndices.end(), profileIdx);
    if (it != m_selectedContourIndices.end()) m_selectedContourIndices.erase(it);
    else m_selectedContourIndices.push_back(profileIdx);
}

ValidationSummary RevolveTool::validate() const
{
    if (!m_document) {
        return ValidationSummary::error(QStringLiteral("NO_DOC"), QStringLiteral("No active PartDocument is attached."));
    }
    Model::Sketch* sketch = (!m_isCut && m_thinEnabled)
        ? findTargetSketchAllowOpen(m_document.data(), m_selectedSketchId)
        : findTargetSketch(m_document.data(), m_selectedSketchId);
    if (!sketch) {
        return ValidationSummary::error(QStringLiteral("NO_SKETCH"),
            m_thinEnabled ? QStringLiteral("No 2D sketch found for Thin Revolve.")
                          : QStringLiteral("No closed 2D sketch found."));
    }
    if (m_isCut && !findTargetActiveFeature(m_document.data(), -1)) {
        return ValidationSummary::error(QStringLiteral("NO_TARGET_BODY"), QStringLiteral("Cut Revolve requires an active 3D solid body."));
    }
    if (m_axisMode == 3 && !m_hasCustomAxis) {
        return ValidationSummary::error(QStringLiteral("NO_CUSTOM_AXIS"), QStringLiteral("Click a sketch line or linear 3D edge to set Picked Axis."));
    }
    if (m_axisMode == 3 && m_hasCustomAxis &&
        axisCrossesClosedProfilesInterior(*sketch, m_selectedContourIndices, m_customAxisOrigin, m_customAxisDir)) {
        return ValidationSummary::error(
            QStringLiteral("AXIS_CROSSES_PROFILE"),
            QStringLiteral("Axis crosses the interior of the closed profile (self-intersecting solid). Pick a boundary or exterior line."));
    }
    if (!m_angleValid || !std::isfinite(m_angleDeg) || m_angleDeg <= 1e-6 || m_angleDeg > 360.0 + 1e-9) {
        return ValidationSummary::error(QStringLiteral("INVALID_ANGLE"), QStringLiteral("Revolution angle must be within (0, 360] degrees."));
    }
    if (m_thinEnabled && (!m_thin1Valid || !std::isfinite(m_thinThicknessMm) || m_thinThicknessMm <= 1e-4)) {
        return ValidationSummary::error(QStringLiteral("INVALID_THIN"), QStringLiteral("Thin Revolve wall thickness must be > 0 mm."));
    }
    return ValidationSummary::ok();
}

bool RevolveTool::isReadyToPreview() const
{
    const ValidationSummary summary = validate();
    return summary.valid && !summary.hasErrors();
}

TopoDS_Shape RevolveTool::buildPreviewShape(bool& outIsCut) const
{
    outIsCut = m_isCut;
    if (!isReadyToPreview() || !m_document) return TopoDS_Shape();
    Model::Sketch* sketch = (!m_isCut && m_thinEnabled)
        ? findTargetSketchAllowOpen(m_document.data(), m_selectedSketchId)
        : findTargetSketch(m_document.data(), m_selectedSketchId);
    if (!sketch) return TopoDS_Shape();

    if (m_isCut) {
        Model::IFeature* target = findTargetActiveFeature(m_document.data(), -1);
        if (!target) return TopoDS_Shape();
        Model::CutRevolveFeature preview(-999);
        preview.setSketch(sketch);
        preview.setTargetBody(target);
        preview.setAngle(std::min(m_angleDeg, 360.0));
        preview.setMidPlane(m_midPlane);
        preview.setReverseDirection(m_reverseDir);
        preview.setSelectedProfileIndices(m_selectedContourIndices);
        if (m_axisMode == 0) preview.useAutoCenterline();
        else if (m_axisMode == 1) preview.useSketchYAxis();
        else if (m_axisMode == 2) preview.useSketchXAxis();
        else if (m_pickedSketchLineId >= 0) preview.useSketchLineAxis(m_pickedSketchLineId);
        else preview.setAxis(m_customAxisOrigin.x(), m_customAxisOrigin.y(), m_customAxisOrigin.z(),
                             m_customAxisDir.x(), m_customAxisDir.y(), m_customAxisDir.z());
        return preview.recompute() ? preview.shape() : TopoDS_Shape();
    }

    Model::RevolveFeature preview(-999);
    preview.setSketch(sketch);
    preview.setAngle(std::min(m_angleDeg, 360.0));
    preview.setAngle2(m_angle2Deg);
    preview.setMidPlane(m_midPlane);
    preview.setReverseDirection(m_reverseDir);
    preview.setSelectedProfileIndices(m_selectedContourIndices);
    Model::ThinFeatureSpec thin;
    thin.enabled = m_thinEnabled;
    thin.mode = static_cast<Model::ThinDirectionMode>(std::clamp(m_thinMode, 0, 2));
    thin.thickness1Mm = m_thinThicknessMm;
    thin.thickness2Mm = m_thinThickness2Mm;
    preview.setThinFeatureSpec(thin);
    if (m_mergeResult) {
        if (auto* tb = findTargetActiveFeature(m_document.data(), -1)) {
            preview.setMergeResult(true);
            preview.setMergeTargetFeature(tb);
        }
    }
    if (m_axisMode == 0) preview.useAutoCenterline();
    else if (m_axisMode == 1) preview.useSketchYAxis();
    else if (m_axisMode == 2) preview.useSketchXAxis();
    else if (m_pickedSketchLineId >= 0) preview.useSketchLineAxis(m_pickedSketchLineId);
    else preview.setAxis(m_customAxisOrigin.x(), m_customAxisOrigin.y(), m_customAxisOrigin.z(),
                         m_customAxisDir.x(), m_customAxisDir.y(), m_customAxisDir.z());
    return preview.recompute() ? preview.shape() : TopoDS_Shape();
}

std::unique_ptr<QUndoCommand> RevolveTool::commit()
{
    if (!isReadyToPreview() || !m_document) return nullptr;
    Model::Sketch* sketch = (!m_isCut && m_thinEnabled)
        ? findTargetSketchAllowOpen(m_document.data(), m_selectedSketchId)
        : findTargetSketch(m_document.data(), m_selectedSketchId);
    if (!sketch) return nullptr;

    if (m_isCut) {
        Model::IFeature* target = findTargetActiveFeature(m_document.data(), -1);
        if (!target) return nullptr;
        auto cutRev = std::make_unique<Model::CutRevolveFeature>(m_document->nextObjectId());
        cutRev->setSketch(sketch);
        cutRev->setTargetBody(target);
        cutRev->setAngle(std::min(m_angleDeg, 360.0));
        cutRev->setMidPlane(m_midPlane);
        cutRev->setReverseDirection(m_reverseDir);
        cutRev->setSelectedProfileIndices(m_selectedContourIndices);
        if (m_axisMode == 0) cutRev->useAutoCenterline();
        else if (m_axisMode == 1) cutRev->useSketchYAxis();
        else if (m_axisMode == 2) cutRev->useSketchXAxis();
        else if (m_pickedSketchLineId >= 0) cutRev->useSketchLineAxis(m_pickedSketchLineId);
        else cutRev->setAxis(m_customAxisOrigin.x(), m_customAxisOrigin.y(), m_customAxisOrigin.z(),
                             m_customAxisDir.x(), m_customAxisDir.y(), m_customAxisDir.z());
        if (!cutRev->recompute()) {
            if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("CUT_REVOLVE_FAILED"), cutRev->errorMessage()));
            return nullptr;
        }
        return std::make_unique<AddSolidFeatureCommand>(m_document.data(), std::move(cutRev), QStringLiteral("Cut Revolve"));
    }

    auto revolve = std::make_unique<Model::RevolveFeature>(m_document->nextObjectId());
    revolve->setSketch(sketch);
    revolve->setAngle(std::min(m_angleDeg, 360.0));
    revolve->setAngle2(m_angle2Deg);
    revolve->setMidPlane(m_midPlane);
    revolve->setReverseDirection(m_reverseDir);
    revolve->setSelectedProfileIndices(m_selectedContourIndices);
    Model::ThinFeatureSpec thin;
    thin.enabled = m_thinEnabled;
    thin.mode = static_cast<Model::ThinDirectionMode>(std::clamp(m_thinMode, 0, 2));
    thin.thickness1Mm = m_thinThicknessMm;
    thin.thickness2Mm = m_thinThickness2Mm;
    revolve->setThinFeatureSpec(thin);
    if (m_mergeResult) {
        if (auto* tb = findTargetActiveFeature(m_document.data(), -1)) {
            revolve->setMergeResult(true);
            revolve->setMergeTargetFeature(tb);
        }
    }
    if (m_axisMode == 0) revolve->useAutoCenterline();
    else if (m_axisMode == 1) revolve->useSketchYAxis();
    else if (m_axisMode == 2) revolve->useSketchXAxis();
    else if (m_pickedSketchLineId >= 0) revolve->useSketchLineAxis(m_pickedSketchLineId);
    else revolve->setAxis(m_customAxisOrigin.x(), m_customAxisOrigin.y(), m_customAxisDir.norm() > 0 ? m_customAxisOrigin.z() : 0.0,
                          m_customAxisDir.x(), m_customAxisDir.y(), m_customAxisDir.z());

    if (!revolve->recompute()) {
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("REVOLVE_FAILED"), revolve->errorMessage()));
        return nullptr;
    }
    return std::make_unique<AddSolidFeatureCommand>(m_document.data(), std::move(revolve), QStringLiteral("Revolve"));
}

void RevolveTool::onCancel()
{
    m_selectedSketchId = -1;
    m_pickedSketchLineId = -1;
    m_selectedContourIndices.clear();
}

QString RevolveTool::liveMetricText() const
{
    if (!m_document) return QStringLiteral("No active document");
    Model::Sketch* sketch = findTargetSketch(m_document.data(), m_selectedSketchId);
    if (!sketch) return QStringLiteral("Waiting for a closed 2D sketch");

    const auto val = validate();
    if (!val.valid && !val.diagnostics.empty()) {
        return val.diagnostics.front().message;
    }

    QString axisStr = QStringLiteral("Auto CLine");
    if (m_axisMode == 1) axisStr = QStringLiteral("Sketch Y");
    else if (m_axisMode == 2) axisStr = QStringLiteral("Sketch X");
    else if (m_axisMode == 3) axisStr = m_customAxisLabel.isEmpty() ? QStringLiteral("Picked Axis") : m_customAxisLabel;

    return QStringLiteral("%1 | %2 | %3%4°")
        .arg(m_isCut ? QStringLiteral("Cut") : QStringLiteral("Boss"))
        .arg(axisStr)
        .arg(m_midPlane ? QStringLiteral("Mid ") : QString())
        .arg(m_angleDeg, 0, 'f', 1);
}

DiagnosticSeverity RevolveTool::liveMetricSeverity() const
{
    const ValidationSummary summary = validate();
    return (!summary.valid || summary.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

} // namespace TubeCAD::App
