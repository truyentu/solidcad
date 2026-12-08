// libs/TubeCAD.App/tools/surface/SurfaceWave2Tools.cpp
// Layer 4 headless implementations for SF-02 (Torus/Cone/DrawOnPlane)
// and SF-22 (Deformers & Quadize) — ZERO QtWidgets/VTK.
#include <surface/SurfaceWave2Tools.h>

#include <Eigen/Geometry>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace TubeCAD::App {
namespace {

constexpr double kPi = 3.14159265358979323846;

CommandDescriptor makeDesc(const QString& id, const QString& label, const QString& group,
                           const QString& icon, const QString& tooltip)
{
    CommandDescriptor d;
    d.id = id;
    d.label = label;
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = group;
    d.iconPath = icon;
    d.tooltip = tooltip;
    return d;
}

Eigen::Vector3d axisFromIndex(int idx) noexcept
{
    if (idx == 1) return Eigen::Vector3d::UnitY();
    if (idx == 2) return Eigen::Vector3d::UnitZ();
    return Eigen::Vector3d::UnitX();
}

Eigen::Vector3d orthoUpForAxis(int idx) noexcept
{
    return (idx == 2) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitZ();
}

void computeCageBounds(const SubDCore::SubDCage& cage, Eigen::Vector3d& outMin, Eigen::Vector3d& outMax)
{
    if (cage.empty()) { outMin = Eigen::Vector3d::Zero(); outMax = Eigen::Vector3d::Zero(); return; }
    outMin = cage.vertices().front();
    outMax = cage.vertices().front();
    for (const auto& p : cage.vertices()) {
        outMin = outMin.cwiseMin(p);
        outMax = outMax.cwiseMax(p);
    }
}

std::vector<Eigen::Vector3d> buildDefaultSCurve(const SubDCore::SubDCage& cage, int axisIdx, double amplitudeMm)
{
    Eigen::Vector3d bMin, bMax;
    computeCageBounds(cage, bMin, bMax);
    const Eigen::Vector3d center = 0.5 * (bMin + bMax);
    const Eigen::Vector3d axis = axisFromIndex(axisIdx);
    const Eigen::Vector3d up = orthoUpForAxis(axisIdx);
    const Eigen::Vector3d side = up.cross(axis).normalized();
    const double span = std::max(40.0, (bMax - bMin).cwiseAbs().dot(axis));
    std::vector<Eigen::Vector3d> pts;
    pts.reserve(17);
    for (int i = 0; i <= 16; ++i) {
        const double t = static_cast<double>(i) / 16.0;
        const double s = (t - 0.5) * span;
        const double bend = amplitudeMm * std::sin(2.0 * kPi * t);
        const double lift = 0.25 * amplitudeMm * (1.0 - std::cos(2.0 * kPi * t));
        pts.push_back(center + axis * s + side * bend + up * lift);
    }
    return pts;
}

} // namespace

// ============================================================================
// 1. SurfaceTorusConeDrawTool (SF-02: Torus / Cone / Draw on 3D Plane)
// ============================================================================

SurfaceTorusConeDrawTool::SurfaceTorusConeDrawTool(std::shared_ptr<SurfaceToolSession> session, int modeIdx)
    : m_session(std::move(session)), m_modeIdx(std::clamp(modeIdx, 0, 2))
{
    m_torusOpts.majorRadiusMm = 60.0;
    m_torusOpts.minorRadiusMm = 18.0;
    m_coneOpts.bottomRadiusMm = 30.0;
    m_coneOpts.topRadiusMm = 0.0;
    m_coneOpts.heightMm = 60.0;
    m_drawOpts.polygon2D = {{-60.0, -40.0}, {60.0, -40.0}, {60.0, 40.0}, {-60.0, 40.0}};
    m_drawOpts.mode = SubDCore::DrawOnPlaneMode::QuadPatch4Corner;
}

CommandDescriptor SurfaceTorusConeDrawTool::descriptor() const
{
    return makeDesc(QStringLiteral("surf.wave2.torus_cone"), QStringLiteral("Create Torus / Cone / Draw on Plane"),
                    QStringLiteral("Start & Scan"), QStringLiteral("sf_create_prim"),
                    QStringLiteral("SF-02: Create 100% quad Torus, Cone/Frustum, or Draw on 3D Plane"));
}

PropertySchema SurfaceTorusConeDrawTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Primitive"),
                                    {QStringLiteral("Torus"), QStringLiteral("Cone / Frustum"), QStringLiteral("Draw on Plane")}, m_modeIdx});
    s.addField(NumericExprField{QStringLiteral("majorRadiusMm"), QStringLiteral("Major Radius R"), QStringLiteral("mm"), 2.0, 2000.0, 2.0, m_torusOpts.majorRadiusMm});
    s.addField(NumericExprField{QStringLiteral("minorRadiusMm"), QStringLiteral("Minor Radius r"), QStringLiteral("mm"), 0.5, 1000.0, 1.0, m_torusOpts.minorRadiusMm});
    s.addField(NumericExprField{QStringLiteral("bottomRadiusMm"), QStringLiteral("Base Radius"), QStringLiteral("mm"), 0.0, 2000.0, 2.0, m_coneOpts.bottomRadiusMm});
    s.addField(NumericExprField{QStringLiteral("topRadiusMm"), QStringLiteral("Top Radius"), QStringLiteral("mm"), 0.0, 2000.0, 2.0, m_coneOpts.topRadiusMm});
    s.addField(NumericExprField{QStringLiteral("heightMm"), QStringLiteral("Height"), QStringLiteral("mm"), 1.0, 2000.0, 5.0, m_coneOpts.heightMm});
    s.addField(CheckboxField{QStringLiteral("pureQuadCap"), QStringLiteral("Pure Quad Cap"), m_coneOpts.pureQuadCap});
    s.addField(NumericExprField{QStringLiteral("planeTiltDeg"), QStringLiteral("Plane Tilt"), QStringLiteral("deg"), -89.0, 89.0, 5.0, m_planeTiltDeg});
    return s;
}

void SurfaceTorusConeDrawTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_lastDiagCode.clear();
    m_metricSeverity = DiagnosticSeverity::Info;
    static const char* kNames[3] = {"Torus", "Cone / Frustum", "Draw on Plane"};
    m_metricText = QStringLiteral("Ready: %1 (100% quad manifold)").arg(QString::fromLatin1(kNames[m_modeIdx]));
}

void SurfaceTorusConeDrawTool::onEntityPicked(const PickHit&) {}

void SurfaceTorusConeDrawTool::setPlaneFrame(const Eigen::Vector3d& origin, const Eigen::Vector3d& uAxis, const Eigen::Vector3d& vAxis)
{
    m_drawOpts.planeOrigin = origin; m_drawOpts.planeU = uAxis; m_drawOpts.planeV = vAxis;
    m_hasExplicitPlane = true;
}

void SurfaceTorusConeDrawTool::setPolygon2D(const std::vector<Eigen::Vector2d>& polygon2D) { m_drawOpts.polygon2D = polygon2D; }

void SurfaceTorusConeDrawTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    auto num = [&](const char* u) { return SurfaceToolSession::parseNumeric(value, QString::fromLatin1(u), ok); };
    if (key == QLatin1String("mode")) m_modeIdx = SurfaceToolSession::parseChoiceIndex(value, {QStringLiteral("Torus"), QStringLiteral("Cone"), QStringLiteral("DrawOnPlane")});
    else if (key == QLatin1String("majorRadiusMm")) { const double v = num("mm"); if (ok) m_torusOpts.majorRadiusMm = v; }
    else if (key == QLatin1String("minorRadiusMm")) { const double v = num("mm"); if (ok) m_torusOpts.minorRadiusMm = v; }
    else if (key == QLatin1String("majorSegs")) { const double v = num(""); if (ok) m_torusOpts.majorSegs = static_cast<int>(std::llround(v)); }
    else if (key == QLatin1String("minorSegs")) { const double v = num(""); if (ok) m_torusOpts.minorSegs = static_cast<int>(std::llround(v)); }
    else if (key == QLatin1String("bottomRadiusMm")) { const double v = num("mm"); if (ok) m_coneOpts.bottomRadiusMm = v; }
    else if (key == QLatin1String("topRadiusMm")) { const double v = num("mm"); if (ok) m_coneOpts.topRadiusMm = v; }
    else if (key == QLatin1String("heightMm")) { const double v = num("mm"); if (ok) m_coneOpts.heightMm = v; }
    else if (key == QLatin1String("radialSegs")) { const double v = num(""); if (ok) m_coneOpts.radialSegs = static_cast<int>(std::llround(v)); }
    else if (key == QLatin1String("heightSegs")) { const double v = num(""); if (ok) m_coneOpts.heightSegs = static_cast<int>(std::llround(v)); }
    else if (key == QLatin1String("capped")) m_coneOpts.capped = SurfaceToolSession::parseBool(value, m_coneOpts.capped);
    else if (key == QLatin1String("pureQuadCap")) m_coneOpts.pureQuadCap = SurfaceToolSession::parseBool(value, m_coneOpts.pureQuadCap);
    else if (key == QLatin1String("drawMode")) {
        const int dm = SurfaceToolSession::parseChoiceIndex(value, {QStringLiteral("QuadPatch4Corner"), QStringLiteral("PolygonGridFill")});
        m_drawOpts.mode = (dm == 1) ? SubDCore::DrawOnPlaneMode::PolygonGridFill : SubDCore::DrawOnPlaneMode::QuadPatch4Corner;
    } else if (key == QLatin1String("nx")) { const double v = num(""); if (ok) m_drawOpts.nx = std::max(1, static_cast<int>(std::llround(v))); }
    else if (key == QLatin1String("ny")) { const double v = num(""); if (ok) m_drawOpts.ny = std::max(1, static_cast<int>(std::llround(v))); }
    else if (key == QLatin1String("planeTiltDeg")) { const double v = num("deg"); if (ok) m_planeTiltDeg = v; }
}

SubDCore::DrawOnPlaneOptions SurfaceTorusConeDrawTool::buildDrawOnPlaneOptions() const
{
    SubDCore::DrawOnPlaneOptions opts = m_drawOpts;
    if (!m_hasExplicitPlane) {
        const Model::ReferencePlane* chosen = nullptr;
        if (m_session && m_session->partDocument) {
            for (const auto& rp : m_session->partDocument->referencePlanes()) {
                if (!rp.isDefault && rp.isVisible) chosen = &rp;
            }
            if (!chosen && !m_session->partDocument->referencePlanes().empty()) {
                chosen = &m_session->partDocument->referencePlanes().front();
            }
        }
        if (chosen && std::abs(m_planeTiltDeg) < 1e-6) {
            const auto o = chosen->plane.origin();
            const auto u = chosen->plane.xAxis();
            const auto v = chosen->plane.yAxis();
            opts.planeOrigin = Eigen::Vector3d(o.x(), o.y(), o.z());
            opts.planeU = Eigen::Vector3d(u.x(), u.y(), u.z());
            opts.planeV = Eigen::Vector3d(v.x(), v.y(), v.z());
        } else {
            const double rad = m_planeTiltDeg * kPi / 180.0;
            opts.planeOrigin = Eigen::Vector3d::Zero();
            opts.planeU = Eigen::Vector3d::UnitX();
            opts.planeV = Eigen::Vector3d(0.0, std::cos(rad), std::sin(rad));
        }
    }
    return opts;
}

ValidationSummary SurfaceTorusConeDrawTool::validate() const
{
    if (!m_session) return ValidationSummary::error(QStringLiteral("ERR_NO_SESSION"), QStringLiteral("No Surface session."));
    if (m_modeIdx == 0) {
        if (!std::isfinite(m_torusOpts.majorRadiusMm) || !std::isfinite(m_torusOpts.minorRadiusMm) ||
            !(m_torusOpts.majorRadiusMm > m_torusOpts.minorRadiusMm && m_torusOpts.minorRadiusMm > 0.0) ||
            m_torusOpts.majorSegs < 6 || m_torusOpts.minorSegs < 4) {
            return ValidationSummary::error(QStringLiteral("ERR_INVALID_TORUS_PARAMS"),
                                            QStringLiteral("Torus requires R > r > 0, majorSegs >= 6, minorSegs >= 4."));
        }
    } else if (m_modeIdx == 1) {
        if (!std::isfinite(m_coneOpts.heightMm) || !std::isfinite(m_coneOpts.bottomRadiusMm) || !std::isfinite(m_coneOpts.topRadiusMm) ||
            m_coneOpts.heightMm <= 0.0 || m_coneOpts.bottomRadiusMm < 0.0 || m_coneOpts.topRadiusMm < 0.0 ||
            (m_coneOpts.bottomRadiusMm <= 0.0 && m_coneOpts.topRadiusMm <= 0.0) || m_coneOpts.radialSegs < 6) {
            return ValidationSummary::error(QStringLiteral("ERR_INVALID_CONE_PARAMS"),
                                            QStringLiteral("Cone requires h > 0, at least one radius > 0, radialSegs >= 6."));
        }
    } else if (m_drawOpts.polygon2D.size() < 3ULL) {
        return ValidationSummary::error(QStringLiteral("ERR_INVALID_DRAW_ON_PLANE"),
                                        QStringLiteral("Draw on Plane requires >= 3 non-self-intersecting 2D points."));
    }
    return ValidationSummary::ok();
}

bool SurfaceTorusConeDrawTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceTorusConeDrawTool::commit()
{
    const auto v = validate();
    if (!v.valid || !m_session) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_lastDiagCode = v.diagnostics.empty() ? QStringLiteral("ERR_INVALID_PARAMS") : v.diagnostics.front().code;
        m_metricText = v.diagnostics.empty() ? m_lastDiagCode : QStringLiteral("%1: %2").arg(m_lastDiagCode, v.diagnostics.front().message);
        return nullptr;
    }

    const SubDCore::Wave2PrimitiveResult res = (m_modeIdx == 0)
        ? SubDCore::SubDWave2Primitives::makeTorus(m_torusOpts)
        : (m_modeIdx == 1) ? SubDCore::SubDWave2Primitives::makeCone(m_coneOpts)
                           : SubDCore::SubDWave2Primitives::makeDrawOnPlane(buildDrawOnPlaneOptions());

    if (!res.ok || res.cage.empty()) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_lastDiagCode = QString::fromStdString(res.diagnosticCode);
        m_metricText = QStringLiteral("%1: %2").arg(m_lastDiagCode, QString::fromStdString(res.errorMessage));
        return nullptr;
    }

    const SubDCore::SubDCage before = m_session->activeCage;
    if (m_session->inSubDEditMode && !before.empty()) m_session->pushLocalUndoSnapshot();
    m_session->activeCage = res.cage;
    m_session->clearTopologyBoundWave2State(true);
    m_session->clearSelection();
    m_session->checkCageSelfIntersection();
    m_session->notifyTopologyChanged();
    m_lastDiagCode.clear();
    m_metricSeverity = DiagnosticSeverity::Info;
    static const char* kNames[3] = {"Torus", "Cone / Frustum", "Draw on Plane"};
    m_metricText = QStringLiteral("%1 (%2 quads \u00B7 %3% quad)")
        .arg(QString::fromLatin1(kNames[m_modeIdx])).arg(res.cage.faceCount()).arg(res.stats.quadRatio * 100.0, 0, 'f', 0);
    return m_session->makeLocalCageUndoCommand(QStringLiteral("Create %1").arg(QString::fromLatin1(kNames[m_modeIdx])),
                                               before, m_session->activeCage);
}

void SurfaceTorusConeDrawTool::onCancel() {}

// ============================================================================
// 2. SurfaceDeformQuadizeTool (SF-22: Bend / Twist / Taper / Hinge / Curve / Quadize)
// ============================================================================

SurfaceDeformQuadizeTool::SurfaceDeformQuadizeTool(std::shared_ptr<SurfaceToolSession> session, int modeIdx)
    : m_session(std::move(session)), m_modeIdx(std::clamp(modeIdx, 0, 5)) {}

CommandDescriptor SurfaceDeformQuadizeTool::descriptor() const
{
    return makeDesc(QStringLiteral("surf.wave2.curve_deform"), QStringLiteral("Curve Deform / Bend / Twist / Taper / Hinge"),
                    QStringLiteral("Sub-D Model"), QStringLiteral("sf_edit_cage"),
                    QStringLiteral("SF-22: Deform Sub-D cage (Bend, Twist, Taper, Hinge, Curve RMF) or Quadize to 100% quad"));
}

PropertySchema SurfaceDeformQuadizeTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Deformer"),
                                    {QStringLiteral("Bend"), QStringLiteral("Twist"), QStringLiteral("Taper"),
                                     QStringLiteral("Hinge"), QStringLiteral("Curve Deform"), QStringLiteral("Quadize")}, m_modeIdx});
    s.addField(SegmentedToggleField{QStringLiteral("axis"), QStringLiteral("Axis"), {QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z")}, m_axisIdx});
    s.addField(NumericExprField{QStringLiteral("angleDeg"), QStringLiteral("Angle"), QStringLiteral("deg"), -360.0, 360.0, 5.0, m_angleDeg});
    s.addField(NumericExprField{QStringLiteral("startScale"), QStringLiteral("Start Scale"), QString(), 0.05, 5.0, 0.1, m_startScale});
    s.addField(NumericExprField{QStringLiteral("endScale"), QStringLiteral("End Scale"), QString(), 0.05, 5.0, 0.1, m_endScale});
    s.addField(NumericExprField{QStringLiteral("hingeSteps"), QStringLiteral("Hinge Steps"), QString(), 1.0, 16.0, 1.0, static_cast<double>(m_hingeSteps)});
    s.addField(CheckboxField{QStringLiteral("rotateOnly"), QStringLiteral("Hinge Rotate Only"), m_rotateOnly});
    s.addField(NumericExprField{QStringLiteral("curveAmplitudeMm"), QStringLiteral("Curve Amp"), QStringLiteral("mm"), -200.0, 200.0, 5.0, m_curveAmplitudeMm});
    s.addField(CheckboxField{QStringLiteral("respectPinned"), QStringLiteral("Respect Pinned"), m_respectPinned});
    return s;
}

void SurfaceDeformQuadizeTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; m_lastDiagCode.clear(); m_metricSeverity = DiagnosticSeverity::Info;
    m_metricText = QStringLiteral("Deform / Quadize ready.");
}

void SurfaceDeformQuadizeTool::onEntityPicked(const PickHit&) {}

void SurfaceDeformQuadizeTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    auto num = [&](const char* u) { return SurfaceToolSession::parseNumeric(value, QString::fromLatin1(u), ok); };
    if (key == QLatin1String("mode")) m_modeIdx = SurfaceToolSession::parseChoiceIndex(value, {QStringLiteral("Bend"), QStringLiteral("Twist"), QStringLiteral("Taper"), QStringLiteral("Hinge"), QStringLiteral("CurveDeform"), QStringLiteral("Quadize")});
    else if (key == QLatin1String("axis")) m_axisIdx = SurfaceToolSession::parseChoiceIndex(value, {QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z")});
    else if (key == QLatin1String("angleDeg")) { const double v = num("deg"); if (ok) m_angleDeg = v; }
    else if (key == QLatin1String("startScale")) { const double v = num(""); if (ok) m_startScale = v; }
    else if (key == QLatin1String("endScale")) { const double v = num(""); if (ok) m_endScale = v; }
    else if (key == QLatin1String("hingeSteps")) { const double v = num(""); if (ok) m_hingeSteps = std::clamp(static_cast<int>(std::llround(v)), 1, 16); }
    else if (key == QLatin1String("rotateOnly")) m_rotateOnly = SurfaceToolSession::parseBool(value, m_rotateOnly);
    else if (key == QLatin1String("curveAmplitudeMm")) { const double v = num("mm"); if (ok) m_curveAmplitudeMm = v; }
    else if (key == QLatin1String("respectPinned")) m_respectPinned = SurfaceToolSession::parseBool(value, m_respectPinned);
    else if (key == QLatin1String("allowBreakHardCreases")) m_allowBreakHardCreases = SurfaceToolSession::parseBool(value, m_allowBreakHardCreases);
}

ValidationSummary SurfaceDeformQuadizeTool::validate() const
{
    if (!m_session || m_session->activeCage.empty()) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_CAGE"), QStringLiteral("No active Sub-D cage."));
    }
    if (m_modeIdx == 2 && (m_startScale <= 0.05 || m_endScale <= 0.05)) {
        return ValidationSummary::error(QStringLiteral("ERR_DEFORM_DEGENERATE_SCALE"), QStringLiteral("Taper scale must be > 0.05."));
    }
    return ValidationSummary::ok();
}

bool SurfaceDeformQuadizeTool::isReadyToPreview() const { return validate().valid; }

bool SurfaceDeformQuadizeTool::evaluateDeform(const SubDCore::SubDCage& input, SubDCore::SubDCage& outCage,
                                              QString& outDiagCode, QString& outSummary) const
{
    Eigen::Vector3d bMin, bMax;
    computeCageBounds(input, bMin, bMax);
    const Eigen::Vector3d center = 0.5 * (bMin + bMax), axis = axisFromIndex(m_axisIdx), up = orthoUpForAxis(m_axisIdx);

    if (m_modeIdx == 5) {
        SubDCore::QuadizeOptions qo;
        qo.allowBreakHardCreases = m_allowBreakHardCreases;
        const auto qr = SubDCore::SubDQuadizeOps::quadizeCage(input, qo);
        outDiagCode = QString::fromStdString(qr.diagnosticCode);
        if (!qr.ok) { outSummary = QString::fromStdString(qr.errorMessage); return false; }
        outCage = qr.cage;
        outSummary = QStringLiteral("Quadize OK: %1 quads (%2% quad \u00B7 %3 creases kept)")
            .arg(qr.cage.faceCount()).arg(qr.stats.quadRatio * 100.0, 0, 'f', 0).arg(qr.preservedCreaseEdges);
        return true;
    }

    SubDCore::CageDeformResult dr;
    if (m_modeIdx == 0) {
        SubDCore::BendDeformOptions bo;
        bo.origin = center; bo.spineAxis = axis; bo.bendDir = up; bo.angleDeg = m_angleDeg; bo.respectPinned = m_respectPinned;
        dr = SubDCore::SubDCageDeformers::deformBend(input, bo);
    } else if (m_modeIdx == 1) {
        SubDCore::TwistDeformOptions to;
        to.origin = center; to.twistAxis = axis; to.totalAngleDeg = m_angleDeg; to.respectPinned = m_respectPinned;
        dr = SubDCore::SubDCageDeformers::deformTwist(input, to);
    } else if (m_modeIdx == 2) {
        SubDCore::TaperDeformOptions tp;
        tp.origin = center; tp.taperAxis = axis; tp.startScale = m_startScale; tp.endScale = m_endScale; tp.respectPinned = m_respectPinned;
        dr = SubDCore::SubDCageDeformers::deformTaper(input, tp);
    } else if (m_modeIdx == 3) {
        SubDCore::HingeDeformOptions ho;
        ho.faceIndices = !m_hingeFaces.empty() ? m_hingeFaces : (m_session ? m_session->selectedFaces : std::vector<int>{});
        if (ho.faceIndices.empty() && input.faceCount() > 0) ho.faceIndices.push_back(0);
        bool hasAxis = false;
        if (m_session && !m_session->selectedEdges.empty()) {
            const auto e = m_session->selectedEdges.front();
            if (e.first >= 0 && e.second >= 0 && e.first != e.second &&
                static_cast<size_t>(e.first) < input.vertexCount() && static_cast<size_t>(e.second) < input.vertexCount()) {
                ho.hingeP0 = input.vertices()[static_cast<size_t>(e.first)];
                ho.hingeP1 = input.vertices()[static_cast<size_t>(e.second)];
                hasAxis = true;
            }
        }
        if (!hasAxis && input.faceCount() > 0) {
            const auto& f0 = input.faces()[static_cast<size_t>(std::clamp(ho.faceIndices.front(), 0, static_cast<int>(input.faceCount()) - 1))];
            if (f0.size() >= 2ULL && static_cast<size_t>(f0[0]) < input.vertexCount() && static_cast<size_t>(f0[1]) < input.vertexCount()) {
                ho.hingeP0 = input.vertices()[static_cast<size_t>(f0[0])];
                ho.hingeP1 = input.vertices()[static_cast<size_t>(f0[1])];
            }
        }
        ho.angleDeg = m_angleDeg; ho.steps = m_hingeSteps; ho.rotateOnly = m_rotateOnly;
        dr = SubDCore::SubDCageDeformers::deformHinge(input, ho);
    } else {
        SubDCore::CurveDeformOptions co;
        co.curvePoints = !m_curvePoints.empty() ? m_curvePoints : buildDefaultSCurve(input, m_axisIdx, m_curveAmplitudeMm);
        co.sourceOrigin = center; co.sourceAxis = axis; co.sourceUp = up; co.respectPinned = m_respectPinned;
        dr = SubDCore::SubDCageDeformers::deformAlongCurve(input, co);
    }

    outDiagCode = QString::fromStdString(dr.diagnosticCode);
    if (!dr.ok) { outSummary = QString::fromStdString(dr.errorMessage); return false; }
    outCage = dr.cage;
    static const char* kNames[5] = {"Bend", "Twist", "Taper", "Hinge", "Curve Deform (RMF)"};
    outSummary = QStringLiteral("%1 OK: %2 quads \u00B7 0 non-manifold")
        .arg(QString::fromLatin1(kNames[m_modeIdx])).arg(dr.cage.faceCount());
    return true;
}

bool SurfaceDeformQuadizeTool::buildPreviewCage(SubDCore::SubDCage& outCage, QString* outDiagCode, QString* outMessage) const
{
    if (!m_session || m_session->activeCage.empty()) return false;
    QString code, msg;
    const bool ok = evaluateDeform(m_session->activeCage, outCage, code, msg);
    if (outDiagCode) *outDiagCode = code;
    if (outMessage) *outMessage = msg;
    return ok;
}

std::unique_ptr<QUndoCommand> SurfaceDeformQuadizeTool::commit()
{
    const auto v = validate();
    if (!v.valid || !m_session) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_lastDiagCode = v.diagnostics.empty() ? QStringLiteral("ERR_DEFORM_INVALID_PARAMS") : v.diagnostics.front().code;
        m_metricText = v.diagnostics.empty() ? m_lastDiagCode : QStringLiteral("%1: %2").arg(m_lastDiagCode, v.diagnostics.front().message);
        return nullptr;
    }

    SubDCore::SubDCage nextCage;
    QString code, summary;
    if (!evaluateDeform(m_session->activeCage, nextCage, code, summary)) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_lastDiagCode = code;
        m_metricText = code.isEmpty() ? summary : QStringLiteral("%1: %2").arg(code, summary);
        return nullptr;
    }

    const SubDCore::SubDCage before = m_session->activeCage;
    m_session->pushLocalUndoSnapshot();
    m_session->activeCage = std::move(nextCage);
    if (m_session->activeCage.vertexCount() != before.vertexCount() ||
        m_session->activeCage.faceCount() != before.faceCount()) {
        m_session->clearTopologyBoundWave2State(false);
        m_session->clearSelection();
    }
    m_session->checkCageSelfIntersection();
    m_session->notifyTopologyChanged();
    m_lastDiagCode.clear();
    m_metricSeverity = DiagnosticSeverity::Info;
    m_metricText = summary;
    return m_session->makeLocalCageUndoCommand(QStringLiteral("Sub-D Deform"), before, m_session->activeCage);
}

void SurfaceDeformQuadizeTool::onCancel() {}

} // namespace TubeCAD::App
