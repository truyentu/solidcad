// libs/TubeCAD.App/tools/sketch/SketchSmartFitTools.cpp
// Interactive 2D Smart Fit STL (Live Section -> SketchLine/Arc/Circle) & Project 3D tools.

#include "SketchFabTools.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Model/Sketch/SketchProjectionAndFit.h>

#include <Eigen/Core>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

namespace TubeCAD::App {

namespace {

NumericExprField makeNumField(const char* key, const char* label, double defVal,
                              double minVal, double maxVal, const char* unit, double step = 1.0)
{
    return NumericExprField{
        QString::fromLatin1(key), QString::fromLatin1(label), QString::fromLatin1(unit),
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

bool finiteVec3(const Eigen::Vector3d& v)
{
    return std::isfinite(v.x()) && std::isfinite(v.y()) && std::isfinite(v.z());
}

} // namespace

// ============================================================================
// 5. SketchSmartFitStlTool
// ============================================================================

SketchSmartFitStlTool::SketchSmartFitStlTool(std::shared_ptr<SketchToolState> state)
    : SketchFabToolBase(std::move(state)) {}

CommandDescriptor SketchSmartFitStlTool::descriptor() const
{
    return makeSketchDesc("sketch.smart_fit_stl", "Smart Fit STL", "Ref", "live_slice",
                          "Convert active STL Live Section polylines into editable CAD Lines/Arcs/Circles");
}

PropertySchema SketchSmartFitStlTool::propertySchema() const
{
    PropertySchema s;
    s.addField(makeNumField("rdp_eps", "Fit Tolerance", m_rdpEpsMm, 0.01, 5.0, "mm", 0.02));
    s.addField(makeNumField("corner_deg", "Corner Split", m_cornerDeg, 5.0, 90.0, "deg", 5.0));
    s.addField(makeNumField("min_pts", "Min Points", m_minPts, 3.0, 500.0, "", 1.0));
    s.addField(CheckboxField{QStringLiteral("as_construction"), QStringLiteral("Import as Construction"), m_asConstruction});
    s.addField(LiveMetricBanner{QStringLiteral("fit_stl_status"), QStringLiteral("Smart Fit"),
                                liveMetricSeverity(), liveMetricText()});
    return s;
}

void SketchSmartFitStlTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Smart Fit STL: projects active Live Section polylines onto the sketch plane and fits Lines/Arcs/Circles."));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SketchSmartFitStlTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("rdp_eps")) { const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok); m_epsValid = ok; if (ok) m_rdpEpsMm = v; }
    else if (key == QLatin1String("corner_deg")) { const double v = parseScanNumericProperty(value, QStringLiteral("deg"), ok); m_cornerValid = ok; if (ok) m_cornerDeg = v; }
    else if (key == QLatin1String("min_pts")) { const double v = parseScanNumericProperty(value, QString(), ok); m_minPtsValid = ok; if (ok) m_minPts = v; }
    else if (key == QLatin1String("as_construction")) { if (const auto* b = std::get_if<bool>(&value)) m_asConstruction = *b; }
}

int SketchSmartFitStlTool::countEligiblePolylines() const
{
    if (!m_state || !m_state->scanState) return 0;
    const size_t minCount = static_cast<size_t>(std::max(3LL, std::llround(m_minPts)));
    int eligible = 0;
    for (const auto& pl : m_state->scanState->liveSection.polylinesWorld) {
        size_t finiteCount = 0;
        for (const auto& p : pl) {
            if (finiteVec3(p)) ++finiteCount;
        }
        if (finiteCount >= minCount) ++eligible;
    }
    return eligible;
}

ValidationSummary SketchSmartFitStlTool::validate() const
{
    if (!activeSketch()) return ValidationSummary::error(QStringLiteral("NO_ACTIVE_SKETCH"), QStringLiteral("No active sketch."));
    if (!m_epsValid || !m_cornerValid || !m_minPtsValid) {
        return ValidationSummary::error(QStringLiteral("INVALID_NUMBER"), QStringLiteral("Enter valid Smart Fit numeric parameters."));
    }
    if (m_rdpEpsMm < 0.01 || m_rdpEpsMm > 5.0 || m_cornerDeg < 5.0 || m_cornerDeg > 90.0 ||
        m_minPts < 3.0 || m_minPts > 500.0) {
        return ValidationSummary::error(QStringLiteral("OUT_OF_RANGE"),
                                        QStringLiteral("Tolerance 0.01..5 mm, Corner 5..90 deg, Min Points 3..500."));
    }
    if (!m_state || !m_state->scanState || m_state->scanState->liveSection.polylinesWorld.empty()) {
        return ValidationSummary::error(QStringLiteral("NO_LIVE_SLICE"),
                                        QStringLiteral("No Live Section polylines found. Run Live Slice on an STL scan first."));
    }
    if (countEligiblePolylines() == 0) {
        return ValidationSummary::error(QStringLiteral("NO_ELIGIBLE_POLYLINES"),
                                        QStringLiteral("No Live Section polylines meet the Min Points threshold."));
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> SketchSmartFitStlTool::commit()
{
    auto* sketch = activeSketch();
    if (!sketch || !validate().valid || !m_state || !m_state->scanState) return nullptr;

    const auto& polylines = m_state->scanState->liveSection.polylinesWorld;
    const size_t minCount = static_cast<size_t>(std::max(3LL, std::llround(m_minPts)));
    const Geometry::Plane& plane = sketch->plane();

    Model::SmartFitOptions opts;
    opts.rdpEpsilonMm = m_rdpEpsMm;
    opts.cornerAngleDeg = m_cornerDeg;
    opts.construction = m_asConstruction;

    SketchSnapshot before = captureSketchSnapshot(*sketch);
    int totalLines = 0;
    int totalArcs = 0;
    int totalCircles = 0;

    for (const auto& plWorld : polylines) {
        std::vector<Eigen::Vector2d> poly2D;
        poly2D.reserve(plWorld.size());
        for (const auto& p : plWorld) {
            if (!finiteVec3(p)) continue;
            const auto [u, v] = plane.toLocal2D(Geometry::Point3(p.x(), p.y(), p.z()));
            if (std::isfinite(u) && std::isfinite(v)) poly2D.emplace_back(u, v);
        }
        if (poly2D.size() < minCount) continue;

        const double closeTol = std::max(0.25, 2.5 * m_rdpEpsMm);
        const bool isClosed = (poly2D.size() >= 4) && ((poly2D.front() - poly2D.back()).norm() <= closeTol);
        const auto fit = Model::SketchProjectionAndFit::smartFitPolylineToSketch(*sketch, poly2D, isClosed, opts);
        if (fit.success) {
            totalLines += fit.lineCount;
            totalArcs += fit.arcCount;
            totalCircles += fit.circleCount;
        }
    }

    if (totalLines + totalArcs + totalCircles == 0) {
        restoreSketchSnapshot(*sketch, before);
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(
                QStringLiteral("ERR_SMART_FIT_EMPTY"),
                QStringLiteral("Smart Fit could not extract any CAD primitives from active Live Section.")));
        }
        return nullptr;
    }

    SketchSnapshot after = captureSketchSnapshot(*sketch);
    return std::make_unique<SketchEntitiesUndoCommand>(
        m_state, m_state->activeSketchId, std::move(before), std::move(after),
        QStringLiteral("Smart Fit STL (%1L/%2A/%3C)").arg(totalLines).arg(totalArcs).arg(totalCircles), true);
}

QString SketchSmartFitStlTool::liveMetricText() const
{
    if (!m_state || !m_state->scanState) return QStringLiteral("0 Live Section polylines");
    const int total = static_cast<int>(m_state->scanState->liveSection.polylinesWorld.size());
    const int eligible = countEligiblePolylines();
    if (total == 0) return QStringLiteral("0 Live Section polylines — run Live Slice first");
    return QStringLiteral("%1 / %2 Live Section polyline(s) ready (tol %3 mm)")
        .arg(eligible).arg(total).arg(m_rdpEpsMm, 0, 'f', 2);
}

DiagnosticSeverity SketchSmartFitStlTool::liveMetricSeverity() const
{
    return validate().valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

// ============================================================================
// 6. SketchProject3DTool
// ============================================================================

SketchProject3DTool::SketchProject3DTool(std::shared_ptr<SketchToolState> state)
    : SketchFabToolBase(std::move(state)) {}

CommandDescriptor SketchProject3DTool::descriptor() const
{
    return makeSketchDesc("sketch.project_3d", "Project 3D", "Ref", "fit_plane",
                          "Project active 3D solid body edges and reference datums onto the active 2D sketch plane");
}

PropertySchema SketchProject3DTool::propertySchema() const
{
    PropertySchema s;
    s.addField(CheckboxField{QStringLiteral("include_bodies"), QStringLiteral("Project Active 3D Bodies"), m_includeBodies});
    s.addField(CheckboxField{QStringLiteral("include_datums"), QStringLiteral("Project Reference Planes/Origin"), m_includeDatums});
    s.addField(CheckboxField{QStringLiteral("as_construction"), QStringLiteral("As Construction Geometry"), m_asConstruction});
    s.addField(LiveMetricBanner{QStringLiteral("proj_status"), QStringLiteral("Project 3D"),
                                liveMetricSeverity(), liveMetricText()});
    return s;
}

void SketchProject3DTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Project 3D: project active 3D solid edges and/or reference axes onto this sketch."));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SketchProject3DTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (const auto* b = std::get_if<bool>(&value)) {
        if (key == QLatin1String("include_bodies")) m_includeBodies = *b;
        else if (key == QLatin1String("include_datums")) m_includeDatums = *b;
        else if (key == QLatin1String("as_construction")) m_asConstruction = *b;
    }
}

int SketchProject3DTool::activeBodyCount() const
{
    if (!m_state || !m_state->partDocument) return 0;
    const int regCount = m_state->partDocument->bodyRegistry().activeCount();
    if (regCount > 0) return regCount;
    return m_state->partDocument->shape().IsNull() ? 0 : 1;
}

int SketchProject3DTool::availableDatumCount() const
{
    int count = 1; // World origin + coordinate axes
    if (m_state && m_state->partDocument) {
        for (const auto& rp : m_state->partDocument->referencePlanes()) {
            if (!rp.isDefault) ++count;
        }
    }
    if (m_state && m_state->externalPointsProvider) {
        count += static_cast<int>(m_state->externalPointsProvider().size());
    }
    if (m_state && m_state->externalAxesProvider) {
        count += static_cast<int>(m_state->externalAxesProvider().size());
    }
    return count;
}

ValidationSummary SketchProject3DTool::validate() const
{
    if (!activeSketch()) return ValidationSummary::error(QStringLiteral("NO_ACTIVE_SKETCH"), QStringLiteral("No active sketch."));
    if (!m_includeBodies && !m_includeDatums) {
        return ValidationSummary::error(QStringLiteral("NOTHING_SELECTED"),
                                        QStringLiteral("Enable 3D Bodies and/or Reference Datums to project."));
    }
    if (m_includeBodies && !m_includeDatums && activeBodyCount() == 0) {
        return ValidationSummary::error(QStringLiteral("NO_ACTIVE_BODIES"),
                                        QStringLiteral("No active 3D solid bodies found. Enable Reference Datums or create a solid body."));
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> SketchProject3DTool::commit()
{
    auto* sketch = activeSketch();
    if (!sketch || !validate().valid || !m_state) return nullptr;

    SketchSnapshot before = captureSketchSnapshot(*sketch);
    int totalCreated = 0;

    if (m_includeBodies && m_state->partDocument) {
        const auto bodies = m_state->partDocument->bodyRegistry().activeBodies();
        if (!bodies.empty()) {
            for (const auto& rec : bodies) {
                if (rec.shape.IsNull()) continue;
                const auto res = Model::SketchProjectionAndFit::project3DShapeToSketch(*sketch, rec.shape, m_asConstruction);
                if (res.success) totalCreated += static_cast<int>(res.createdEntityIds.size());
            }
        } else if (!m_state->partDocument->shape().IsNull()) {
            const auto res = Model::SketchProjectionAndFit::project3DShapeToSketch(
                *sketch, m_state->partDocument->shape(), m_asConstruction);
            if (res.success) totalCreated += static_cast<int>(res.createdEntityIds.size());
        }
    }

    if (m_includeDatums) {
        const Geometry::Plane& pl = sketch->plane();
        const Geometry::Vector3 uAx = pl.xAxis();
        const Geometry::Vector3 vAx = pl.yAxis();
        auto hasPlaneProjection = [&](const Eigen::Vector3d& dir) {
            const double du = dir.x() * uAx.x() + dir.y() * uAx.y() + dir.z() * uAx.z();
            const double dv = dir.x() * vAx.x() + dir.y() * vAx.y() + dir.z() * vAx.z();
            return std::hypot(du, dv) > 1e-4;
        };

        const Eigen::Vector3d worldAxes[3] = {
            Eigen::Vector3d::UnitX(), Eigen::Vector3d::UnitY(), Eigen::Vector3d::UnitZ()
        };
        int projectedWorldAxes = 0;
        for (const auto& ax : worldAxes) {
            if (!hasPlaneProjection(ax)) continue;
            const auto res = Model::SketchProjectionAndFit::project3DPointsOrAxisToSketch(
                *sketch, Eigen::Vector3d::Zero(), ax, 50.0, m_asConstruction);
            if (res.success) {
                totalCreated += static_cast<int>(res.createdEntityIds.size());
                ++projectedWorldAxes;
            }
            if (projectedWorldAxes >= 2) break;
        }

        if (m_state->partDocument) {
            for (const auto& rp : m_state->partDocument->referencePlanes()) {
                if (rp.isDefault) continue;
                const auto o = rp.plane.origin();
                const auto x = rp.plane.xAxis();
                const Eigen::Vector3d origin3D(o.x(), o.y(), o.z());
                const Eigen::Vector3d dir3D(x.x(), x.y(), x.z());
                const std::optional<Eigen::Vector3d> optDir = hasPlaneProjection(dir3D)
                    ? std::optional<Eigen::Vector3d>(dir3D) : std::nullopt;
                const auto res = Model::SketchProjectionAndFit::project3DPointsOrAxisToSketch(
                    *sketch, origin3D, optDir, 40.0, m_asConstruction);
                if (res.success) totalCreated += static_cast<int>(res.createdEntityIds.size());
            }
        }

        // SolidWorks Convert/Project: project user 3D Datum Points as snappable 2D SketchPoints
        if (m_state->externalPointsProvider) {
            for (const auto& dp : m_state->externalPointsProvider()) {
                if (!finiteVec3(dp.pos)) continue;
                const auto res = Model::SketchProjectionAndFit::project3DPointsOrAxisToSketch(
                    *sketch, dp.pos, std::nullopt, 0.0, m_asConstruction);
                if (res.success) totalCreated += static_cast<int>(res.createdEntityIds.size());
            }
        }

        // Project user 3D Datum Lines / Cylinder & Stud Axes (pierce point + projected axis segment)
        if (m_state->externalAxesProvider) {
            const Eigen::Vector3d plO(pl.origin().x(), pl.origin().y(), pl.origin().z());
            const Eigen::Vector3d plN = Eigen::Vector3d(pl.normal().x(), pl.normal().y(), pl.normal().z()).normalized();
            for (const auto& ax : m_state->externalAxesProvider()) {
                if (!finiteVec3(ax.p1) || !finiteVec3(ax.p2)) continue;
                const Eigen::Vector3d seg = ax.p2 - ax.p1;
                const double segLen = seg.norm();
                if (segLen < 1e-6) continue;
                const Eigen::Vector3d unitDir = seg / segLen;
                const Eigen::Vector3d mid = 0.5 * (ax.p1 + ax.p2);

                // If axis pierces sketch plane (e.g. Stud/Bolt or Cylinder Axis), add exact pierce point!
                const double denom = unitDir.dot(plN);
                if (std::abs(denom) > 0.15) {
                    const double t = (plO - ax.p1).dot(plN) / denom;
                    const Eigen::Vector3d pierce = ax.p1 + t * unitDir;
                    if (finiteVec3(pierce)) {
                        const auto pRes = Model::SketchProjectionAndFit::project3DPointsOrAxisToSketch(
                            *sketch, pierce, std::nullopt, 0.0, m_asConstruction);
                        if (pRes.success) totalCreated += static_cast<int>(pRes.createdEntityIds.size());
                    }
                }
                if (hasPlaneProjection(unitDir)) {
                    const auto lRes = Model::SketchProjectionAndFit::project3DPointsOrAxisToSketch(
                        *sketch, mid, unitDir, std::max(20.0, 0.5 * segLen), m_asConstruction);
                    if (lRes.success) totalCreated += static_cast<int>(lRes.createdEntityIds.size());
                }
            }
        }
    }

    if (totalCreated == 0) {
        restoreSketchSnapshot(*sketch, before);
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(
                QStringLiteral("ERR_NOTHING_PROJECTED"), QStringLiteral("No geometry was projected onto the active sketch.")));
        }
        return nullptr;
    }

    SketchSnapshot after = captureSketchSnapshot(*sketch);
    return std::make_unique<SketchEntitiesUndoCommand>(
        m_state, m_state->activeSketchId, std::move(before), std::move(after),
        QStringLiteral("Project 3D (%1 entities)").arg(totalCreated), true);
}

QString SketchProject3DTool::liveMetricText() const
{
    const auto v = validate();
    if (!v.valid && !v.diagnostics.empty()) return v.diagnostics.front().message;
    return QStringLiteral("%1 solid body(s) | %2 datum(s) ready%3")
        .arg(activeBodyCount()).arg(availableDatumCount())
        .arg(m_asConstruction ? QStringLiteral(" [Construction]") : QString());
}

DiagnosticSeverity SketchProject3DTool::liveMetricSeverity() const
{
    return validate().valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

} // namespace TubeCAD::App
