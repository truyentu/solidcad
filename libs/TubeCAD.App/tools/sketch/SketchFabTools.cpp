// libs/TubeCAD.App/tools/sketch/SketchFabTools.cpp
// Interactive 2D fabrication tools (Slot, Polygon, Offset 2D, Mouse Hole) & safe snapshot Undo.

#include "SketchFabTools.h"

#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include <TubeCAD/Model/Sketch/SketchFabOps.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchWave2Ops.h>

#include <Eigen/Core>

#include <algorithm>
#include <cmath>
#include <utility>

namespace TubeCAD::App {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kCornerTol = 1e-4;

NumericExprField makeNumField(const char* key, const char* label, double defVal,
                              double minVal, double maxVal, const char* unit, double step = 1.0)
{
    return NumericExprField{
        QString::fromUtf8(key), QString::fromUtf8(label), QString::fromUtf8(unit),
        minVal, maxVal, step, defVal};
}

CommandDescriptor makeSketchDesc(const char* id, const char* label, const char* group,
                                 const char* icon, const char* tooltip)
{
    CommandDescriptor d;
    d.id = QString::fromLatin1(id);
    d.label = QString::fromLatin1(label);
    d.tab = WorkflowTab::Sketch2D;
    d.ribbonGroup = QString::fromLatin1(group);
    d.iconPath = QString::fromLatin1(icon);
    d.tooltip = QString::fromLatin1(tooltip);
    d.requiresSketchMode = true;
    return d;
}

bool linesShareValidCorner(const Model::SketchLine* l1, const Model::SketchLine* l2)
{
    if (!l1 || !l2 || l1 == l2) return false;
    const auto* a0 = l1->startPoint();
    const auto* a1 = l1->endPoint();
    const auto* b0 = l2->startPoint();
    const auto* b1 = l2->endPoint();
    if (!a0 || !a1 || !b0 || !b1) return false;

    const Eigen::Vector2d pA0(a0->x(), a0->y()), pA1(a1->x(), a1->y());
    const Eigen::Vector2d pB0(b0->x(), b0->y()), pB1(b1->x(), b1->y());
    struct Pair { Eigen::Vector2d c1, o1, c2, o2; };
    const Pair pairs[4] = {
        {pA0, pA1, pB0, pB1}, {pA0, pA1, pB1, pB0},
        {pA1, pA0, pB0, pB1}, {pA1, pA0, pB1, pB0}
    };
    for (const auto& pr : pairs) {
        if ((pr.c1 - pr.c2).norm() > kCornerTol) continue;
        const Eigen::Vector2d v1 = pr.o1 - pr.c1;
        const Eigen::Vector2d v2 = pr.o2 - pr.c2;
        const double len1 = v1.norm(), len2 = v2.norm();
        if (len1 <= kCornerTol || len2 <= kCornerTol) continue;
        const Eigen::Vector2d t1 = v1 / len1, t2 = v2 / len2;
        const double cross = std::abs(t1.x() * t2.y() - t1.y() * t2.x());
        if (cross > 1e-5 && (t1 + t2).norm() > 1e-9) return true;
    }
    return false;
}

} // namespace

// ============================================================================
// 1. SketchSlotTool
// ============================================================================

SketchSlotTool::SketchSlotTool(std::shared_ptr<SketchToolState> state)
    : SketchFabToolBase(std::move(state)) {}

CommandDescriptor SketchSlotTool::descriptor() const
{
    return makeSketchDesc("sketch.slot", "Slot", "Draw", "sk_slot",
                          "Create closed obround bolt slot in active 2D sketch");
}

PropertySchema SketchSlotTool::propertySchema() const
{
    PropertySchema s;
    s.addField(makeNumField("cx", "Center X", m_cx, -5000.0, 5000.0, "mm"));
    s.addField(makeNumField("cy", "Center Y", m_cy, -5000.0, 5000.0, "mm"));
    s.addField(makeNumField("length", "Center Dist", m_length, 1.0, 2000.0, "mm"));
    s.addField(makeNumField("width", "Slot Width", m_width, 0.5, 500.0, "mm"));
    s.addField(makeNumField("angle", "Angle", m_angleDeg, -180.0, 180.0, "deg", 5.0));
    s.addField(LiveMetricBanner{QStringLiteral("slot_status"), QStringLiteral("Slot"),
                                liveMetricSeverity(), liveMetricText()});
    return s;
}

void SketchSlotTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Slot: set center, length, width, and angle, then press OK."));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SketchSlotTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("cx")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); m_cxValid = ok; if (ok) m_cx = v; }
    else if (key == QLatin1String("cy")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); m_cyValid = ok; if (ok) m_cy = v; }
    else if (key == QLatin1String("length")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); m_lengthValid = ok; if (ok) m_length = v; }
    else if (key == QLatin1String("width")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); m_widthValid = ok; if (ok) m_width = v; }
    else if (key == QLatin1String("angle")) { const double v = parseScanNumericProperty(value, QStringLiteral("deg"), ok); m_angleValid = ok; if (ok) m_angleDeg = v; }
}

ValidationSummary SketchSlotTool::validate() const
{
    if (!activeSketch()) return ValidationSummary::error(QStringLiteral("NO_ACTIVE_SKETCH"), QStringLiteral("No active sketch."));
    if (!m_cxValid || !m_cyValid || !m_lengthValid || !m_widthValid || !m_angleValid) {
        return ValidationSummary::error(QStringLiteral("INVALID_NUMBER"), QStringLiteral("Enter valid numeric slot dimensions."));
    }
    if (m_cx < -5000.0 || m_cx > 5000.0 || m_cy < -5000.0 || m_cy > 5000.0) {
        return ValidationSummary::error(QStringLiteral("CENTER_OUT_OF_RANGE"), QStringLiteral("Center coordinates must be within [-5000, 5000] mm."));
    }
    if (m_length < 1.0 || m_length > 2000.0 || m_width < 0.5 || m_width > 500.0) {
        return ValidationSummary::error(QStringLiteral("INVALID_SLOT"), QStringLiteral("Length must be 1..2000 mm and width 0.5..500 mm."));
    }
    if (m_angleDeg < -180.0 || m_angleDeg > 180.0) {
        return ValidationSummary::error(QStringLiteral("INVALID_ANGLE"), QStringLiteral("Angle must be within [-180, 180] deg."));
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> SketchSlotTool::commit()
{
    auto* sketch = activeSketch();
    if (!sketch || !validate().valid) return nullptr;

    const double rad = m_angleDeg * kPi / 180.0;
    const double hx = 0.5 * m_length * std::cos(rad);
    const double hy = 0.5 * m_length * std::sin(rad);

    SketchSnapshot before = captureSketchSnapshot(*sketch);
    const auto res = Model::SketchFabOps::addSlot(*sketch, m_cx - hx, m_cy - hy, m_cx + hx, m_cy + hy, m_width);
    if (!res.success) {
        restoreSketchSnapshot(*sketch, before);
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(res.errorCode, QStringLiteral("Failed to create slot.")));
        return nullptr;
    }
    SketchSnapshot after = captureSketchSnapshot(*sketch);
    return std::make_unique<SketchEntitiesUndoCommand>(
        m_state, m_state->activeSketchId, std::move(before), std::move(after),
        QStringLiteral("Sketch Slot %1x%2").arg(m_length, 0, 'f', 1).arg(m_width, 0, 'f', 1), true);
}

QString SketchSlotTool::liveMetricText() const
{
    const auto v = validate();
    if (!v.valid && !v.diagnostics.empty()) return v.diagnostics.front().message;
    return QStringLiteral("%1 x %2 mm (overall %3 mm, R=%4 mm)")
        .arg(m_length, 0, 'f', 1).arg(m_width, 0, 'f', 1)
        .arg(m_length + m_width, 0, 'f', 1).arg(0.5 * m_width, 0, 'f', 1);
}

DiagnosticSeverity SketchSlotTool::liveMetricSeverity() const
{
    return validate().valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

// ============================================================================
// 2. SketchPolygonTool
// ============================================================================

SketchPolygonTool::SketchPolygonTool(std::shared_ptr<SketchToolState> state)
    : SketchFabToolBase(std::move(state)) {}

CommandDescriptor SketchPolygonTool::descriptor() const
{
    return makeSketchDesc("sketch.polygon", "Polygon", "Draw", "sk_polygon",
                          "Create closed regular N-sided polygon in active 2D sketch");
}

PropertySchema SketchPolygonTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{
        QStringLiteral("circleMode"), QStringLiteral("Circle Mode"),
        {QStringLiteral("Inscribed (Flats)"), QStringLiteral("Circumscribed")},
        m_inscribedAcrossFlats ? 0 : 1});
    s.addField(makeNumField("cx", "Center X", m_cx, -5000.0, 5000.0, "mm"));
    s.addField(makeNumField("cy", "Center Y", m_cy, -5000.0, 5000.0, "mm"));
    s.addField(makeNumField("diameter", "Circle Ø / Flats", 2.0 * m_radius, 1.0, 4000.0, "mm", 1.0));
    s.addField(makeNumField("sides", "Sides (3..40)", m_sides, 3.0, 40.0, "", 1.0));
    s.addField(makeNumField("rot", "Rotation", m_rotDeg, -180.0, 180.0, "deg", 5.0));
    s.addField(LiveMetricBanner{QStringLiteral("poly_status"), QStringLiteral("Polygon"),
                                liveMetricSeverity(), liveMetricText()});
    return s;
}

void SketchPolygonTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Polygon: Inscribed = Across-Flats wrench size (e.g. 17 mm for M10 hex)."));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SketchPolygonTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("circleMode")) {
        if (const auto* idx = std::get_if<int>(&value)) m_inscribedAcrossFlats = (*idx == 0);
        else if (const auto* str = std::get_if<QString>(&value)) m_inscribedAcrossFlats = str->contains(QLatin1String("Inscribed"), Qt::CaseInsensitive);
    }
    else if (key == QLatin1String("cx")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); m_cxValid = ok; if (ok) m_cx = v; }
    else if (key == QLatin1String("cy")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); m_cyValid = ok; if (ok) m_cy = v; }
    else if (key == QLatin1String("diameter")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); m_radiusValid = ok; if (ok) m_radius = 0.5 * v; }
    else if (key == QLatin1String("radius")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); m_radiusValid = ok; if (ok) { m_radius = v; m_inscribedAcrossFlats = false; } }
    else if (key == QLatin1String("sides")) { const double v = parseScanNumericProperty(value, QString(), ok); m_sidesValid = ok; if (ok) m_sides = v; }
    else if (key == QLatin1String("rot")) { const double v = parseScanNumericProperty(value, QStringLiteral("deg"), ok); m_rotValid = ok; if (ok) m_rotDeg = v; }
}

ValidationSummary SketchPolygonTool::validate() const
{
    if (!activeSketch()) return ValidationSummary::error(QStringLiteral("NO_ACTIVE_SKETCH"), QStringLiteral("No active sketch."));
    if (!m_cxValid || !m_cyValid || !m_radiusValid || !m_sidesValid || !m_rotValid) {
        return ValidationSummary::error(QStringLiteral("INVALID_NUMBER"), QStringLiteral("Enter valid numeric polygon parameters."));
    }
    if (m_cx < -5000.0 || m_cx > 5000.0 || m_cy < -5000.0 || m_cy > 5000.0) {
        return ValidationSummary::error(QStringLiteral("CENTER_OUT_OF_RANGE"),
                                        QStringLiteral("Center coordinates must be within [-5000, 5000] mm."));
    }
    const int n = static_cast<int>(std::llround(m_sides));
    if (m_radius < 0.5 || m_radius > 2000.0 || n < 3 || n > 40 || m_rotDeg < -180.0 || m_rotDeg > 180.0) {
        return ValidationSummary::error(QStringLiteral("INVALID_POLYGON"), QStringLiteral("Diameter must be 1..4000 mm and sides 3..40."));
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> SketchPolygonTool::commit()
{
    auto* sketch = activeSketch();
    if (!sketch || !validate().valid) return nullptr;

    const int n = static_cast<int>(std::llround(m_sides));
    SketchSnapshot before = captureSketchSnapshot(*sketch);
    const auto res = Model::SketchWave2Ops::addPolygonWithCircleMode(
        *sketch, m_cx, m_cy, 2.0 * m_radius, n, m_inscribedAcrossFlats, m_rotDeg);
    if (!res.success) {
        restoreSketchSnapshot(*sketch, before);
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(res.errorCode, QStringLiteral("Failed to create polygon.")));
        return nullptr;
    }
    SketchSnapshot after = captureSketchSnapshot(*sketch);
    return std::make_unique<SketchEntitiesUndoCommand>(
        m_state, m_state->activeSketchId, std::move(before), std::move(after),
        QStringLiteral("Sketch %1-gon Ø=%2").arg(n).arg(2.0 * m_radius, 0, 'f', 1), true);
}

QString SketchPolygonTool::liveMetricText() const
{
    const auto v = validate();
    if (!v.valid && !v.diagnostics.empty()) return v.diagnostics.front().message;
    const int n = static_cast<int>(std::llround(m_sides));
    const QString modeStr = m_inscribedAcrossFlats ? QStringLiteral("Inscribed Flats") : QStringLiteral("Circumscribed");
    return QStringLiteral("%1-gon | %2 Ø=%3 mm").arg(n).arg(modeStr).arg(2.0 * m_radius, 0, 'f', 1);
}

DiagnosticSeverity SketchPolygonTool::liveMetricSeverity() const
{
    return validate().valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

// ============================================================================
// 3. SketchOffsetTool -> moved to SketchOffset2DTool.cpp (Stage B-1 B1-S3)
// ============================================================================

// ============================================================================
// 4. SketchCornerReliefTool ("Mouse Hole")
// ============================================================================

SketchCornerReliefTool::SketchCornerReliefTool(std::shared_ptr<SketchToolState> state)
    : SketchFabToolBase(std::move(state)) {}

CommandDescriptor SketchCornerReliefTool::descriptor() const
{
    return makeSketchDesc("sketch.mouse_hole", "Mouse Hole", "Modify", "sk_relief",
                          "Add laser-cut circular corner relief (Mouse Hole) at a 2-line corner");
}

PropertySchema SketchCornerReliefTool::propertySchema() const
{
    PropertySchema s;
    s.addField(makeNumField("radius", "Relief Radius", m_radiusMm, 0.5, 50.0, "mm", 0.5));
    s.addField(makeNumField("bisector_offset", "Corner Shift", m_bisectorOffsetMm, 0.0, 20.0, "mm", 0.25));
    s.addField(CheckboxField{QStringLiteral("apply_all"), QStringLiteral("Apply to Selected / First Corner"), m_applyAllFallback});
    s.addField(LiveMetricBanner{QStringLiteral("relief_status"), QStringLiteral("Mouse Hole"),
                                liveMetricSeverity(), liveMetricText()});
    return s;
}

void SketchCornerReliefTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Mouse Hole: select 2 intersecting lines (or use first detected corner)."));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SketchCornerReliefTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("radius")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); m_radiusValid = ok; if (ok) m_radiusMm = v; }
    else if (key == QLatin1String("bisector_offset")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); m_offsetValid = ok; if (ok) m_bisectorOffsetMm = v; }
    else if (key == QLatin1String("apply_all")) { if (const auto* b = std::get_if<bool>(&value)) m_applyAllFallback = *b; }
}

std::vector<std::pair<int, int>> SketchCornerReliefTool::detectSharedCorners(const Model::Sketch& sketch) const
{
    std::vector<std::pair<int, int>> corners;
    const auto allLines = sketch.lines();
    std::vector<Model::SketchLine*> ordered;
    ordered.reserve(allLines.size());
    for (auto* l : allLines) if (l && !l->isConstruction()) ordered.push_back(l);
    for (auto* l : allLines) if (l && l->isConstruction()) ordered.push_back(l);

    for (size_t i = 0; i < ordered.size(); ++i) {
        for (size_t j = i + 1; j < ordered.size(); ++j) {
            if (linesShareValidCorner(ordered[i], ordered[j])) {
                corners.emplace_back(ordered[i]->id(), ordered[j]->id());
            }
        }
    }
    return corners;
}

bool SketchCornerReliefTool::resolveTargetCorner(const Model::Sketch& sketch, int& line1Id, int& line2Id) const
{
    if (m_state && m_state->selectedEntityIds.size() >= 2) {
        std::vector<const Model::SketchLine*> selLines;
        for (int id : m_state->selectedEntityIds) {
            const auto* ent = sketch.entity(id);
            if (ent && ent->type() == Model::SketchEntityType::Line) {
                selLines.push_back(static_cast<const Model::SketchLine*>(ent));
            }
        }
        for (size_t i = 0; i < selLines.size(); ++i) {
            for (size_t j = i + 1; j < selLines.size(); ++j) {
                if (linesShareValidCorner(selLines[i], selLines[j])) {
                    line1Id = selLines[i]->id();
                    line2Id = selLines[j]->id();
                    return true;
                }
            }
        }
    }
    if (!m_applyAllFallback) return false;
    const auto corners = detectSharedCorners(sketch);
    if (corners.empty()) return false;
    line1Id = corners.front().first;
    line2Id = corners.front().second;
    return true;
}

ValidationSummary SketchCornerReliefTool::validate() const
{
    auto* sketch = activeSketch();
    if (!sketch) return ValidationSummary::error(QStringLiteral("NO_ACTIVE_SKETCH"), QStringLiteral("No active sketch."));
    if (!m_radiusValid || !m_offsetValid) {
        return ValidationSummary::error(QStringLiteral("INVALID_NUMBER"), QStringLiteral("Enter valid relief radius and shift."));
    }
    if (m_radiusMm < 0.5 || m_radiusMm > 50.0) {
        return ValidationSummary::error(QStringLiteral("INVALID_RADIUS"), QStringLiteral("Relief radius must be 0.5..50 mm."));
    }
    if (m_bisectorOffsetMm < 0.0 || m_bisectorOffsetMm > 20.0 || m_bisectorOffsetMm >= m_radiusMm - 1e-3) {
        return ValidationSummary::error(QStringLiteral("ERR_RELIEF_OFFSET_TOO_LARGE"),
                                        QStringLiteral("Corner shift must be >= 0 and smaller than Relief Radius."));
    }
    int l1 = -1, l2 = -1;
    if (!resolveTargetCorner(*sketch, l1, l2)) {
        return ValidationSummary::error(QStringLiteral("NO_SHARED_CORNER"),
                                        QStringLiteral("No valid 2-line corner found. Select 2 intersecting lines or draw a closed shape."));
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> SketchCornerReliefTool::commit()
{
    auto* sketch = activeSketch();
    if (!sketch || !validate().valid) return nullptr;
    int l1 = -1, l2 = -1;
    if (!resolveTargetCorner(*sketch, l1, l2)) return nullptr;

    SketchSnapshot before = captureSketchSnapshot(*sketch);
    const auto res = Model::SketchFabOps::addCornerReliefMouseHole(*sketch, l1, l2, m_radiusMm, m_bisectorOffsetMm);
    if (!res.success) {
        restoreSketchSnapshot(*sketch, before);
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(
                res.errorCode, QStringLiteral("Mouse Hole failed (%1). Reduce radius or check corner.").arg(res.errorCode)));
        }
        return nullptr;
    }
    SketchSnapshot after = captureSketchSnapshot(*sketch);
    return std::make_unique<SketchEntitiesUndoCommand>(
        m_state, m_state->activeSketchId, std::move(before), std::move(after),
        QStringLiteral("Mouse Hole R=%1").arg(m_radiusMm, 0, 'f', 1), true);
}

QString SketchCornerReliefTool::liveMetricText() const
{
    auto* sketch = activeSketch();
    if (!sketch) return QStringLiteral("No active sketch");
    const auto corners = detectSharedCorners(*sketch);
    int l1 = -1, l2 = -1;
    if (!resolveTargetCorner(*sketch, l1, l2)) {
        return QStringLiteral("%1 corner(s) detected — select 2 intersecting lines").arg(static_cast<int>(corners.size()));
    }
    return QStringLiteral("%1 corner(s) detected | Target L%2/L%3 (R=%4 mm)")
        .arg(static_cast<int>(corners.size())).arg(l1).arg(l2).arg(m_radiusMm, 0, 'f', 1);
}

DiagnosticSeverity SketchCornerReliefTool::liveMetricSeverity() const
{
    return validate().valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

} // namespace TubeCAD::App
