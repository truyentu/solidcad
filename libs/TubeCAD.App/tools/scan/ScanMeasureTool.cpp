// libs/TubeCAD.App/tools/scan/ScanMeasureTool.cpp
// Interactive 3D Distance, Angle, and 3-Point Radius measurement tool (ZERO VTK / ZERO QtWidgets).

#include "ScanPrepTools.h"

#include <TubeCAD/Scan/ScanPrepOps.h>

#include <algorithm>
#include <utility>

namespace TubeCAD::App {

Measure3DTool::Measure3DTool(std::shared_ptr<ScanSessionState> state)
    : m_state(std::move(state)) {}

CommandDescriptor Measure3DTool::descriptor() const
{
    return {QStringLiteral("scan.measure"), QStringLiteral("3D Measure"), WorkflowTab::ScanPrep,
            QStringLiteral("Prepare"), QStringLiteral("measure"), QString(),
            QStringLiteral("Measure 3D distance, angle, or 3-point radius"), false};
}

PropertySchema Measure3DTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Mode"),
        {QStringLiteral("Distance"), QStringLiteral("Angle"), QStringLiteral("3-Pt Radius")}, m_modeIndex});
    schema.addField(PickSlotField{QStringLiteral("points"), QStringLiteral("Picked Points"),
        kScanMeshSelectionMask, 0, 3, false});
    schema.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Measurement"),
        liveMetricSeverity(), liveMetricText()});
    return schema;
}

void Measure3DTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_points.clear();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("3D Measure: click points on scan mesh for Distance / Angle / Radius"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void Measure3DTool::onEntityPicked(const PickHit& hit)
{
    if (static_cast<int>(m_points.size()) >= requiredPointCount()) m_points.clear();
    m_points.emplace_back(hit.worldX, hit.worldY, hit.worldZ);
    if (m_ctx.setPromptText) m_ctx.setPromptText(liveMetricText());
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void Measure3DTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("mode")) {
        int nextMode = m_modeIndex;
        if (const auto* idx = std::get_if<int>(&value)) nextMode = std::clamp(*idx, 0, 2);
        else if (const auto* s = std::get_if<QString>(&value)) {
            if (s->compare(QLatin1String("Angle"), Qt::CaseInsensitive) == 0) nextMode = 1;
            else if (s->contains(QLatin1String("Radius"), Qt::CaseInsensitive)) nextMode = 2;
            else nextMode = 0;
        }
        if (nextMode != m_modeIndex) {
            m_modeIndex = nextMode;
            m_points.clear();
        }
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary Measure3DTool::validate() const
{
    ValidationSummary summary = ValidationSummary::ok();
    if (m_modeIndex == 1 && m_points.size() == 3ULL) {
        const auto res = Scan::measureAngle(m_points[0], m_points[1], m_points[2]);
        if (!res.ok) {
            summary.addDiagnostic(DiagnosticSeverity::Warning, QStringLiteral("MEASURE_ANGLE"),
                                  QString::fromStdString(res.errorMessage));
        }
    } else if (m_modeIndex == 2 && m_points.size() == 3ULL) {
        const auto res = Scan::measureThreePointCircle(m_points[0], m_points[1], m_points[2]);
        if (!res.ok) {
            summary.addDiagnostic(DiagnosticSeverity::Warning, QStringLiteral("MEASURE_ARC"),
                                  QString::fromStdString(res.errorMessage));
        }
    }
    return summary;
}

bool Measure3DTool::isReadyToPreview() const { return true; }
std::unique_ptr<QUndoCommand> Measure3DTool::commit() { return nullptr; }
void Measure3DTool::onCancel() { m_points.clear(); }

QString Measure3DTool::liveMetricText() const
{
    if (m_points.empty()) {
        if (m_state && m_state->hasRawMesh()) {
            const auto& b = m_state->rawMesh->bounds();
            const double s = m_state->transform.scale;
            return QStringLiteral("BBox %1 x %2 x %3 mm — pick points")
                .arg(b.extentX() * s, 0, 'f', 1).arg(b.extentY() * s, 0, 'f', 1).arg(b.extentZ() * s, 0, 'f', 1);
        }
        return QStringLiteral("Pick points on scan mesh");
    }
    if (m_modeIndex == 0) {
        if (m_points.size() < 2ULL) {
            return QStringLiteral("P1=(%1, %2, %3) — pick P2")
                .arg(m_points[0].x(), 0, 'f', 2).arg(m_points[0].y(), 0, 'f', 2).arg(m_points[0].z(), 0, 'f', 2);
        }
        const auto d = Scan::measureDistance(m_points[0], m_points[1]);
        return d.ok
            ? QStringLiteral("Dist=%1 mm (dX=%2, dY=%3, dZ=%4)")
                .arg(d.distance, 0, 'f', 3).arg(d.dx, 0, 'f', 2).arg(d.dy, 0, 'f', 2).arg(d.dz, 0, 'f', 2)
            : QString::fromStdString(d.errorMessage);
    }
    if (m_modeIndex == 1) {
        if (m_points.size() < 3ULL) return QStringLiteral("Picked %1/3 pts (P1 -> Vertex -> P2)").arg(m_points.size());
        const auto a = Scan::measureAngle(m_points[0], m_points[1], m_points[2]);
        return a.ok ? QStringLiteral("Angle=%1 deg").arg(a.angleDeg, 0, 'f', 2) : QString::fromStdString(a.errorMessage);
    }
    if (m_points.size() < 3ULL) return QStringLiteral("Picked %1/3 pts for 3-pt circle").arg(m_points.size());
    const auto c = Scan::measureThreePointCircle(m_points[0], m_points[1], m_points[2]);
    return c.ok ? QStringLiteral("R=%1 mm | D=%2 mm").arg(c.radius, 0, 'f', 3).arg(c.diameter, 0, 'f', 3)
                : QString::fromStdString(c.errorMessage);
}

DiagnosticSeverity Measure3DTool::liveMetricSeverity() const
{
    return validate().hasWarnings() ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

} // namespace TubeCAD::App
