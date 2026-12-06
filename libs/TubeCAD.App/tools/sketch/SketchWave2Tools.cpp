// libs/TubeCAD.App/tools/sketch/SketchWave2Tools.cpp
#include "SketchWave2Tools.h"

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchWave2Ops.h>

#include <Eigen/Core>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <variant>

namespace TubeCAD::App {

namespace {

constexpr double kPi = 3.14159265358979323846;

bool linesShareCorner(const Model::SketchLine* l1, const Model::SketchLine* l2)
{
    if (!l1 || !l2 || l1 == l2 || l1->isConstruction() || l2->isConstruction()) return false;
    const auto* a0 = l1->startPoint();
    const auto* a1 = l1->endPoint();
    const auto* b0 = l2->startPoint();
    const auto* b1 = l2->endPoint();
    if (!a0 || !a1 || !b0 || !b1) return false;
    const Eigen::Vector2d pA0(a0->x(), a0->y()), pA1(a1->x(), a1->y());
    const Eigen::Vector2d pB0(b0->x(), b0->y()), pB1(b1->x(), b1->y());
    const Eigen::Vector2d pairs[4][4] = {
        {pA0, pA1, pB0, pB1}, {pA0, pA1, pB1, pB0},
        {pA1, pA0, pB0, pB1}, {pA1, pA0, pB1, pB0}
    };
    for (const auto& pr : pairs) {
        if ((pr[0] - pr[2]).norm() > 1e-4) continue;
        const Eigen::Vector2d v1 = pr[1] - pr[0], v2 = pr[3] - pr[0];
        if (v1.norm() <= 1e-4 || v2.norm() <= 1e-4) continue;
        const Eigen::Vector2d t1 = v1.normalized(), t2 = v2.normalized();
        if (std::abs(t1.x() * t2.y() - t1.y() * t2.x()) > 1e-5) return true;
    }
    return false;
}

int parseChoiceIdx(const PropertyValue& val, const QStringList& opts, int defIdx)
{
    if (const auto* i = std::get_if<int>(&val)) return std::clamp(*i, 0, static_cast<int>(opts.size()) - 1);
    if (const auto* s = std::get_if<QString>(&val)) {
        for (int idx = 0; idx < opts.size(); ++idx) {
            if (opts[idx].compare(s->trimmed(), Qt::CaseInsensitive) == 0) return idx;
        }
    }
    return defIdx;
}

} // namespace

// SketchFilletChamfer2DTool
SketchFilletChamfer2DTool::SketchFilletChamfer2DTool(std::shared_ptr<SketchToolState> state, bool isChamfer)
    : SketchFabToolBase(std::move(state)), m_isChamfer(isChamfer)
    , m_val1Mm(isChamfer ? 5.0 : 8.0), m_val2OrAngle(isChamfer ? 45.0 : 8.0) {}

CommandDescriptor SketchFilletChamfer2DTool::descriptor() const
{
    return {m_isChamfer ? QStringLiteral("sketch.chamfer_2d") : QStringLiteral("sketch.fillet_2d"),
            m_isChamfer ? QStringLiteral("Chamf2D") : QStringLiteral("Fillet2D"),
            WorkflowTab::Sketch2D, QStringLiteral("Modify"),
            m_isChamfer ? QStringLiteral("sk_chamfer2d") : QStringLiteral("sk_fillet2d"), QString(),
            m_isChamfer ? QStringLiteral("2D Sketch Chamfer (Distance-Distance or Angle-Distance) with Virtual Sharp")
                        : QStringLiteral("2D Sketch Fillet with Keep Constrained Corners (Virtual Sharp) & Equal Radius"),
            true};
}

PropertySchema SketchFilletChamfer2DTool::propertySchema() const
{
    PropertySchema s;
    if (m_isChamfer) {
        s.addField(SegmentedToggleField{QStringLiteral("chamferMode"), QStringLiteral("Method"),
            {QStringLiteral("Equal Dist"), QStringLiteral("Dist-Dist"), QStringLiteral("Angle-Dist")}, m_chamferMode});
        s.addField(NumericExprField{QStringLiteral("val1"), QStringLiteral("Distance D1"), QStringLiteral("mm"), 0.2, 1000.0, 1.0, m_val1Mm});
        if (m_chamferMode == 1) s.addField(NumericExprField{QStringLiteral("val2"), QStringLiteral("Distance D2"), QStringLiteral("mm"), 0.2, 1000.0, 1.0, m_val2OrAngle});
        else if (m_chamferMode == 2) s.addField(NumericExprField{QStringLiteral("val2"), QStringLiteral("Angle A"), QStringLiteral("deg"), 5.0, 85.0, 5.0, 45.0});
    } else {
        s.addField(NumericExprField{QStringLiteral("val1"), QStringLiteral("Fillet Radius"), QStringLiteral("mm"), 0.2, 1000.0, 1.0, m_val1Mm});
        s.addField(CheckboxField{QStringLiteral("equalSeries"), QStringLiteral("Equal Radius Relation"), m_equalSeries});
    }
    s.addField(CheckboxField{QStringLiteral("keepSharp"), QStringLiteral("Keep Constrained Corners"), m_keepVirtualSharp});
    s.addField(CheckboxField{QStringLiteral("applyAll"), QStringLiteral("Apply to All Sharp Corners"), m_applyAllCorners});
    s.addField(LiveMetricBanner{liveMetricKey(), m_isChamfer ? QStringLiteral("Chamfer 2D") : QStringLiteral("Fillet 2D"),
                                liveMetricSeverity(), liveMetricText()});
    return s;
}

void SketchFilletChamfer2DTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(m_isChamfer
            ? QStringLiteral("Sketch Chamfer 2D: select 2 lines (or check Apply All) and press OK.")
            : QStringLiteral("Sketch Fillet 2D: select 2 lines (or check Apply All) — Virtual Sharp preserves outer dims."));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SketchFilletChamfer2DTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("chamferMode")) {
        m_chamferMode = parseChoiceIdx(value, {QStringLiteral("Equal Dist"), QStringLiteral("Dist-Dist"), QStringLiteral("Angle-Dist")}, m_chamferMode);
        if (m_chamferMode == 2 && (m_val2OrAngle <= 1.0 || m_val2OrAngle >= 89.0)) m_val2OrAngle = 45.0;
    } else if (key == QLatin1String("val1")) {
        const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok);
        m_val1Valid = ok;
        if (ok) m_val1Mm = v;
    } else if (key == QLatin1String("val2")) {
        const QString u = (m_chamferMode == 2) ? QStringLiteral("deg") : QStringLiteral("mm");
        const double v = parseScanNumericProperty(value, u, ok);
        m_val2Valid = ok;
        if (ok) m_val2OrAngle = v;
    } else if (key == QLatin1String("keepSharp")) {
        if (const auto* b = std::get_if<bool>(&value)) m_keepVirtualSharp = *b;
    } else if (key == QLatin1String("equalSeries")) {
        if (const auto* b = std::get_if<bool>(&value)) m_equalSeries = *b;
    } else if (key == QLatin1String("applyAll")) {
        if (const auto* b = std::get_if<bool>(&value)) m_applyAllCorners = *b;
    }
}

std::vector<std::pair<int, int>> SketchFilletChamfer2DTool::detectTargetCorners(const Model::Sketch& sketch) const
{
    std::vector<std::pair<int, int>> allCorners;
    const auto lines = sketch.lines();
    for (size_t i = 0; i < lines.size(); ++i) {
        for (size_t j = i + 1; j < lines.size(); ++j) {
            if (linesShareCorner(lines[i], lines[j])) {
                allCorners.emplace_back(lines[i]->id(), lines[j]->id());
            }
        }
    }
    if (m_applyAllCorners) return allCorners;
    if (!m_pickedCorners.empty()) {
        std::vector<std::pair<int, int>> valid;
        for (const auto& pc : m_pickedCorners) {
            if (linesShareCorner(dynamic_cast<const Model::SketchLine*>(sketch.entity(pc.first)),
                                 dynamic_cast<const Model::SketchLine*>(sketch.entity(pc.second)))) {
                valid.push_back(pc);
            }
        }
        if (!valid.empty()) return valid;
    }

    if (m_state && m_state->selectedEntityIds.size() >= 2) {
        std::unordered_set<int> sel(m_state->selectedEntityIds.begin(), m_state->selectedEntityIds.end());
        std::vector<std::pair<int, int>> selCorners;
        for (const auto& pr : allCorners) {
            if (sel.count(pr.first) && sel.count(pr.second)) selCorners.push_back(pr);
        }
        if (!selCorners.empty()) return selCorners;
    }
    if (!allCorners.empty()) return {allCorners.front()};
    return {};
}

ValidationSummary SketchFilletChamfer2DTool::validate() const
{
    const auto* sk = activeSketch();
    if (!sk) return ValidationSummary::error(QStringLiteral("NO_SKETCH"), QStringLiteral("No active sketch."));
    if (!m_val1Valid || !m_val2Valid || m_val1Mm <= 0.1) {
        return ValidationSummary::error(QStringLiteral("INVALID_DIM"), QStringLiteral("Enter valid positive radius/distance."));
    }
    if (detectTargetCorners(*sk).empty()) {
        return ValidationSummary::error(QStringLiteral("NO_CORNER"), QStringLiteral("Draw or select at least 1 two-line corner."));
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> SketchFilletChamfer2DTool::commit()
{
    auto* sk = activeSketch();
    if (!sk || !validate().valid) return nullptr;

    SketchSnapshot before = captureSketchSnapshot(*sk);
    int applied = 0;
    int firstArcId = -1;
    const int maxPasses = m_applyAllCorners ? 16 : std::max(1, static_cast<int>(m_pickedCorners.size()));

    for (int pass = 0; pass < maxPasses; ++pass) {
        const auto corners = detectTargetCorners(*sk);
        if (corners.empty()) break;
        const auto [l1, l2] = corners.front();
        Model::SketchOpResult r;
        if (m_isChamfer) {
            const double d2 = (m_chamferMode == 0) ? m_val1Mm : m_val2OrAngle;
            r = Model::SketchWave2Ops::chamferCorner2D(
                *sk, l1, l2, m_val1Mm, d2, m_chamferMode == 2, m_val2OrAngle, m_keepVirtualSharp);
        } else {
            int createdArc = -1;
            r = Model::SketchWave2Ops::filletCornerKeepSharp2D(
                *sk, l1, l2, m_val1Mm, m_keepVirtualSharp,
                (m_equalSeries && firstArcId > 0) ? firstArcId : -1, &createdArc);
            if (r.success && firstArcId <= 0 && createdArc > 0) firstArcId = createdArc;
        }
        if (!r.success) break;
        ++applied;
        if (!m_applyAllCorners && m_pickedCorners.size() <= 1) break;
    }

    if (applied == 0) {
        restoreSketchSnapshot(*sk, before);
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(
                QStringLiteral("CORNER_OP_FAILED"), QStringLiteral("Radius/chamfer exceeds segment length.")));
        }
        return nullptr;
    }
    SketchSnapshot after = captureSketchSnapshot(*sk);
    return std::make_unique<SketchEntitiesUndoCommand>(
        m_state, m_state->activeSketchId, std::move(before), std::move(after),
        QStringLiteral("%1 (%2 corner%3)")
            .arg(m_isChamfer ? QStringLiteral("Sketch Chamfer 2D") : QStringLiteral("Sketch Fillet 2D"))
            .arg(applied)
            .arg(applied == 1 ? QString() : QStringLiteral("s")),
        true);
}

QString SketchFilletChamfer2DTool::liveMetricText() const
{
    const auto* sk = activeSketch();
    if (!sk) return QStringLiteral("No active sketch");
    const auto corners = detectTargetCorners(*sk);
    const QString sharpTag = m_keepVirtualSharp ? QStringLiteral("Virtual Sharp ON") : QStringLiteral("Trim Only");
    if (m_isChamfer) {
        return QStringLiteral("%1 target corner(s) | D1=%2 mm | %3")
            .arg(corners.size()).arg(m_val1Mm, 0, 'f', 1).arg(sharpTag);
    }
    return QStringLiteral("%1 target corner(s) | R=%2 mm | %3")
        .arg(corners.size()).arg(m_val1Mm, 0, 'f', 1).arg(sharpTag);
}

DiagnosticSeverity SketchFilletChamfer2DTool::liveMetricSeverity() const
{
    return validate().valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Warning;
}

// SketchMirror2DTool
SketchMirror2DTool::SketchMirror2DTool(std::shared_ptr<SketchToolState> state)
    : SketchFabToolBase(std::move(state)) {}

CommandDescriptor SketchMirror2DTool::descriptor() const
{
    return {QStringLiteral("sketch.mirror_2d"), QStringLiteral("Mirror"), WorkflowTab::Sketch2D,
            QStringLiteral("Modify"), QStringLiteral("sk_mirror"), QString(),
            QStringLiteral("Mirror 2D entities across a Centerline or selected line with Equal coupling"), true};
}

PropertySchema SketchMirror2DTool::propertySchema() const
{
    PropertySchema s;
    s.addField(CheckboxField{QStringLiteral("copy"), QStringLiteral("Copy Entities (Keep Original)"), m_copyEntities});
    s.addField(NumericExprField{QStringLiteral("axisLineId"), QStringLiteral("Mirror Line ID (-1 Auto CLine)"),
        QString(), -1.0, 100000.0, 1.0, static_cast<double>(m_explicitAxisLineId)});
    s.addField(LiveMetricBanner{liveMetricKey(), QStringLiteral("Mirror 2D"), liveMetricSeverity(), liveMetricText()});
    return s;
}

void SketchMirror2DTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Mirror 2D: draw a Centerline (auto-detected) and press OK to mirror entities."));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SketchMirror2DTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("copy")) {
        if (const auto* b = std::get_if<bool>(&value)) m_copyEntities = *b;
    } else if (key == QLatin1String("axisLineId")) {
        bool ok = false;
        const double v = parseScanNumericProperty(value, QString(), ok);
        m_axisValid = ok;
        if (ok) m_explicitAxisLineId = static_cast<int>(std::llround(v));
    }
}

int SketchMirror2DTool::resolveMirrorAxisLineId(const Model::Sketch& sketch) const
{
    if (m_explicitAxisLineId > 0) {
        const auto* e = sketch.entity(m_explicitAxisLineId);
        if (e && e->type() == Model::SketchEntityType::Line) return m_explicitAxisLineId;
    }
    if (m_state) {
        for (int id : m_state->selectedEntityIds) {
            const auto* e = sketch.entity(id);
            if (e && e->type() == Model::SketchEntityType::Line && e->isConstruction()) return id;
        }
    }
    for (const auto* ln : sketch.lines()) {
        if (ln && ln->isConstruction()) return ln->id();
    }
    if (m_state && !m_state->selectedEntityIds.empty()) {
        const auto* e = sketch.entity(*m_state->selectedEntityIds.rbegin());
        if (e && e->type() == Model::SketchEntityType::Line) return e->id();
    }
    return -1;
}

std::vector<int> SketchMirror2DTool::resolveSourceEntityIds(const Model::Sketch& sketch, int axisLineId) const
{
    std::vector<int> out;
    if (m_state && !m_state->selectedEntityIds.empty()) {
        for (int id : m_state->selectedEntityIds) {
            if (id != axisLineId) out.push_back(id);
        }
        if (!out.empty()) return out;
    }
    for (const auto* ent : sketch.entities()) {
        if (!ent || ent->id() == axisLineId || ent->isConstruction()) continue;
        if (ent->type() != Model::SketchEntityType::Point) out.push_back(ent->id());
    }
    return out;
}

ValidationSummary SketchMirror2DTool::validate() const
{
    const auto* sk = activeSketch();
    if (!sk) return ValidationSummary::error(QStringLiteral("NO_SKETCH"), QStringLiteral("No active sketch."));
    const int axisId = resolveMirrorAxisLineId(*sk);
    if (axisId <= 0) {
        return ValidationSummary::error(QStringLiteral("NO_MIRROR_AXIS"),
            QStringLiteral("Draw a Centerline (CLine) or enter a Mirror Line ID."));
    }
    if (resolveSourceEntityIds(*sk, axisId).empty()) {
        return ValidationSummary::error(QStringLiteral("NO_ENTITIES"),
            QStringLiteral("Draw or select non-construction entities to mirror."));
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> SketchMirror2DTool::commit()
{
    auto* sk = activeSketch();
    if (!sk || !validate().valid) return nullptr;
    const int axisId = resolveMirrorAxisLineId(*sk);
    const auto ids = resolveSourceEntityIds(*sk, axisId);

    SketchSnapshot before = captureSketchSnapshot(*sk);
    const auto res = Model::SketchWave2Ops::mirrorEntitiesAboutLine2D(*sk, ids, axisId, m_copyEntities);
    if (!res.success) {
        restoreSketchSnapshot(*sk, before);
        return nullptr;
    }
    SketchSnapshot after = captureSketchSnapshot(*sk);
    return std::make_unique<SketchEntitiesUndoCommand>(
        m_state, m_state->activeSketchId, std::move(before), std::move(after),
        QStringLiteral("Mirror 2D (%1 entities)").arg(ids.size()), true);
}

QString SketchMirror2DTool::liveMetricText() const
{
    const auto* sk = activeSketch();
    if (!sk) return QStringLiteral("No active sketch");
    const int axisId = resolveMirrorAxisLineId(*sk);
    if (axisId <= 0) return QStringLiteral("Waiting for Centerline (CLine) mirror axis");
    const auto ids = resolveSourceEntityIds(*sk, axisId);
    return QStringLiteral("%1 entity(s) about Line #%2 (%3)")
        .arg(ids.size()).arg(axisId).arg(m_copyEntities ? QStringLiteral("Copy + Equal") : QStringLiteral("Move"));
}

DiagnosticSeverity SketchMirror2DTool::liveMetricSeverity() const
{
    return validate().valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Warning;
}

// SketchPattern2DTool
SketchPattern2DTool::SketchPattern2DTool(std::shared_ptr<SketchToolState> state)
    : SketchFabToolBase(std::move(state)) {}

CommandDescriptor SketchPattern2DTool::descriptor() const
{
    CommandDescriptor d;
    d.id = QStringLiteral("sketch.pattern_2d");
    d.label = QStringLiteral("Pattern");
    d.tab = WorkflowTab::Sketch2D;
    d.ribbonGroup = QStringLiteral("Modify");
    d.iconPath = QStringLiteral("sk_pattern");
    d.tooltip = QStringLiteral("Linear or Circular 2D Sketch Pattern with Instances to Skip");
    d.requiresSketchMode = true;
    return d;
}

PropertySchema SketchPattern2DTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{
        QStringLiteral("mode"), QStringLiteral("Pattern Type"),
        {QStringLiteral("Linear 2D"), QStringLiteral("Circular 2D")}, m_mode});
    if (m_mode == 0) {
        s.addField(NumericExprField{QStringLiteral("dir1Spacing"), QStringLiteral("Dir 1 Spacing"), QStringLiteral("mm"), 0.5, 5000.0, 5.0, m_dir1SpacingMm});
        s.addField(NumericExprField{QStringLiteral("count1"), QStringLiteral("Dir 1 Count"), QString(), 1.0, 100.0, 1.0, static_cast<double>(m_count1)});
        s.addField(NumericExprField{QStringLiteral("dir1Angle"), QStringLiteral("Dir 1 Angle"), QStringLiteral("deg"), -180.0, 180.0, 15.0, m_dir1AngleDeg});
        s.addField(NumericExprField{QStringLiteral("dir2Spacing"), QStringLiteral("Dir 2 Spacing"), QStringLiteral("mm"), 0.5, 5000.0, 5.0, m_dir2SpacingMm});
        s.addField(NumericExprField{QStringLiteral("count2"), QStringLiteral("Dir 2 Count"), QString(), 1.0, 100.0, 1.0, static_cast<double>(m_count2)});
    } else {
        s.addField(NumericExprField{QStringLiteral("cx"), QStringLiteral("Center X"), QStringLiteral("mm"), -5000.0, 5000.0, 5.0, m_centerX});
        s.addField(NumericExprField{QStringLiteral("cy"), QStringLiteral("Center Y"), QStringLiteral("mm"), -5000.0, 5000.0, 5.0, m_centerY});
        s.addField(NumericExprField{QStringLiteral("count1"), QStringLiteral("Instance Count"), QString(), 2.0, 120.0, 1.0, static_cast<double>(std::max(2, m_count1))});
        s.addField(NumericExprField{QStringLiteral("totalAngle"), QStringLiteral("Total / Step Angle"), QStringLiteral("deg"), -360.0, 360.0, 15.0, m_totalAngleDeg});
        s.addField(CheckboxField{QStringLiteral("equalSpacing"), QStringLiteral("Equal Spacing (360°)"), m_equalSpacing});
    }
    s.addField(NumericExprField{QStringLiteral("skipIdx"), QStringLiteral("Skip Instance # (0=None)"), QString(), 0.0, 500.0, 1.0, static_cast<double>(m_skipIndex)});
    s.addField(LiveMetricBanner{liveMetricKey(), QStringLiteral("Pattern 2D"), liveMetricSeverity(), liveMetricText()});
    return s;
}

void SketchPattern2DTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Sketch Pattern 2D: select seed entities (or pattern all) and configure Linear / Circular array."));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SketchPattern2DTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = true;
    if (key == QLatin1String("mode")) {
        m_mode = parseChoiceIdx(value, {QStringLiteral("Linear 2D"), QStringLiteral("Circular 2D")}, m_mode);
        if (m_mode == 1 && m_count1 < 2) m_count1 = 6;
    } else if (key == QLatin1String("dir1Spacing")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); if (ok) m_dir1SpacingMm = v; }
    else if (key == QLatin1String("dir1Angle")) { const double v = parseScanNumericProperty(value, QStringLiteral("deg"), ok); if (ok) m_dir1AngleDeg = v; }
    else if (key == QLatin1String("count1")) { const double v = parseScanNumericProperty(value, QString(), ok); if (ok) m_count1 = static_cast<int>(std::llround(v)); }
    else if (key == QLatin1String("dir2Spacing")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); if (ok) m_dir2SpacingMm = v; }
    else if (key == QLatin1String("count2")) { const double v = parseScanNumericProperty(value, QString(), ok); if (ok) m_count2 = static_cast<int>(std::llround(v)); }
    else if (key == QLatin1String("cx")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); if (ok) m_centerX = v; }
    else if (key == QLatin1String("cy")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); if (ok) m_centerY = v; }
    else if (key == QLatin1String("totalAngle")) { const double v = parseScanNumericProperty(value, QStringLiteral("deg"), ok); if (ok) m_totalAngleDeg = v; }
    else if (key == QLatin1String("equalSpacing")) { if (const auto* b = std::get_if<bool>(&value)) m_equalSpacing = *b; }
    else if (key == QLatin1String("skipIdx")) {
        if (const auto* s = std::get_if<QString>(&value); s && (s->contains(QLatin1Char(',')) || s->contains(QLatin1Char(' ')))) {
            m_skipExpr = s->trimmed(); ok = true;
        } else {
            const double v = parseScanNumericProperty(value, QString(), ok);
            if (ok) { m_skipIndex = std::max(0, static_cast<int>(std::llround(v))); m_skipExpr.clear(); }
        }
    }
    m_numericValid = ok;
}

std::vector<int> SketchPattern2DTool::resolveSeedEntityIds(const Model::Sketch& sketch) const
{
    if (m_state && !m_state->selectedEntityIds.empty()) {
        return std::vector<int>(m_state->selectedEntityIds.begin(), m_state->selectedEntityIds.end());
    }
    std::vector<int> all;
    for (const auto* e : sketch.entities()) {
        if (e && !e->isConstruction() && e->type() != Model::SketchEntityType::Point) all.push_back(e->id());
    }
    return all;
}

std::vector<int> SketchPattern2DTool::parseSkippedIndices() const
{
    if (!m_skipExpr.isEmpty()) {
        std::vector<int> out;
        for (const QString& tok : m_skipExpr.split(QRegularExpression(QStringLiteral("[,;\\s]+")), Qt::SkipEmptyParts)) {
            bool tokOk = false;
            const int idx = tok.toInt(&tokOk);
            if (tokOk && idx > 0) out.push_back(idx);
        }
        return out;
    }
    if (m_skipIndex > 0) return {m_skipIndex};
    return {};
}

ValidationSummary SketchPattern2DTool::validate() const
{
    const auto* sk = activeSketch();
    if (!sk) return ValidationSummary::error(QStringLiteral("NO_SKETCH"), QStringLiteral("No active sketch."));
    if (!m_numericValid) return ValidationSummary::error(QStringLiteral("INVALID_NUMBER"), QStringLiteral("Invalid numeric pattern parameter."));
    if (resolveSeedEntityIds(*sk).empty()) return ValidationSummary::error(QStringLiteral("NO_ENTITIES"), QStringLiteral("Draw or select sketch entities to pattern."));
    if (m_mode == 0 && (m_count1 < 1 || m_count2 < 1 || m_count1 * m_count2 < 2 || m_count1 * m_count2 > 500)) {
        return ValidationSummary::error(QStringLiteral("INVALID_COUNT"), QStringLiteral("Linear grid total instances must be 2..500."));
    }
    if (m_mode == 1 && (m_count1 < 2 || m_count1 > 500 || std::abs(m_totalAngleDeg) <= 1e-3)) {
        return ValidationSummary::error(QStringLiteral("INVALID_CIRCULAR"), QStringLiteral("Circular count must be 2..500 and angle non-zero."));
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> SketchPattern2DTool::commit()
{
    auto* sk = activeSketch();
    if (!sk || !validate().valid) return nullptr;

    const auto seeds = resolveSeedEntityIds(*sk);
    const auto skipped = parseSkippedIndices();
    SketchSnapshot before = captureSketchSnapshot(*sk);

    Model::SketchOpResult res;
    if (m_mode == 0) {
        const double a1 = m_dir1AngleDeg * kPi / 180.0;
        const double a2 = m_dir2AngleDeg * kPi / 180.0;
        const Eigen::Vector2d s1(m_dir1SpacingMm * std::cos(a1), m_dir1SpacingMm * std::sin(a1));
        const Eigen::Vector2d s2(m_dir2SpacingMm * std::cos(a2), m_dir2SpacingMm * std::sin(a2));
        res = Model::SketchWave2Ops::linearPattern2Axis2D(*sk, seeds, s1, m_count1, s2, m_count2, skipped);
    } else {
        res = Model::SketchWave2Ops::circularPatternWithSkip2D(
            *sk, seeds, Eigen::Vector2d(m_centerX, m_centerY), m_count1, m_totalAngleDeg, m_equalSpacing, skipped);
    }

    if (!res.success) {
        restoreSketchSnapshot(*sk, before);
        return nullptr;
    }
    SketchSnapshot after = captureSketchSnapshot(*sk);
    return std::make_unique<SketchEntitiesUndoCommand>(
        m_state, m_state->activeSketchId, std::move(before), std::move(after),
        m_mode == 0 ? QStringLiteral("Linear Pattern 2D (%1x%2)").arg(m_count1).arg(m_count2)
                    : QStringLiteral("Circular Pattern 2D (%1x)").arg(m_count1),
        true);
}

QString SketchPattern2DTool::liveMetricText() const
{
    const auto* sk = activeSketch();
    if (!sk) return QStringLiteral("No active sketch");
    const auto seeds = resolveSeedEntityIds(*sk);
    if (m_mode == 0) {
        return QStringLiteral("Linear %1x%2 (%3 seeds)%4")
            .arg(m_count1).arg(m_count2).arg(seeds.size())
            .arg(m_skipIndex > 0 ? QStringLiteral(" | Skip #%1").arg(m_skipIndex) : QString());
    }
    return QStringLiteral("Circular %1x @ %2° (%3 seeds)%4")
        .arg(m_count1).arg(m_totalAngleDeg, 0, 'f', 0).arg(seeds.size())
        .arg(m_skipIndex > 0 ? QStringLiteral(" | Skip #%1").arg(m_skipIndex) : QString());
}

DiagnosticSeverity SketchPattern2DTool::liveMetricSeverity() const
{
    return validate().valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Warning;
}

} // namespace TubeCAD::App
