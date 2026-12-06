// libs/TubeCAD.App/tools/surface/SurfaceModelAndShapeTools.cpp
// Implements Edit Cage, Quad Draw, Loop/Knife, Bridge/Fill & Return Flange (INS-SF-02/F01..F05).
#include "surface/SurfaceModelAndShapeTools.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace TubeCAD::App {

namespace {

const QStringList kFilterLabels = {QStringLiteral("4 Any"), QStringLiteral("5 Vertex"), QStringLiteral("6 Edge"), QStringLiteral("7 Face")};
const QStringList kTriadLabels = {QStringLiteral("Normal"), QStringLiteral("World"), QStringLiteral("Slide")};
const QStringList kQuadDrawModes = {QStringLiteral("Draw Quad (4 pts)"), QStringLiteral("Wrap Around Tube")};
const QStringList kLoopKnifeModes = {QStringLiteral("Insert Edge Loop"), QStringLiteral("Offset Loop"), QStringLiteral("Chamfer Edge")};
const QStringList kBridgeActions = {QStringLiteral("Subdivide"), QStringLiteral("Dissolve"), QStringLiteral("Delete"), QStringLiteral("Merge Verts"), QStringLiteral("Flip Normals")};

std::vector<SubDCore::EdgePair> collectOpenBoundaryEdges(const SubDCore::SubDCage& cage)
{
    std::unordered_map<uint64_t, std::pair<SubDCore::EdgePair, int>> counts;
    for (const auto& f : cage.faces()) {
        const int n = static_cast<int>(f.size());
        for (int i = 0; i < n; ++i) {
            const int a = f[static_cast<size_t>(i)];
            const int b = f[static_cast<size_t>((i + 1) % n)];
            const uint64_t k = SubDCore::SubDCage::makeEdgeKey(a, b);
            auto& entry = counts[k];
            entry.first = {a, b};
            entry.second += 1;
        }
    }
    std::vector<SubDCore::EdgePair> out;
    for (const auto& [k, pr] : counts) {
        if (pr.second == 1) out.push_back(pr.first);
    }
    return out;
}

} // namespace

// === 1. SurfaceEditCageTool ===
SurfaceEditCageTool::SurfaceEditCageTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceEditCageTool::descriptor() const
{
    CommandDescriptor d;
    d.id = QStringLiteral("surf.edit_cage");
    d.label = QStringLiteral("Edit Cage & Triad Gizmo");
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = QStringLiteral("Sub-D Model");
    d.iconPath = QStringLiteral("sf_edit_cage");
    d.tooltip = QStringLiteral("Direct Sub-D cage editing (4/5/6/7 filter, [W] Triad frame, [A] Additive, [G] Magnet)");
    return d;
}

PropertySchema SurfaceEditCageTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("filterMode"), QStringLiteral("Filter [4/5/6/7]"), kFilterLabels,
                                    m_session ? m_session->filterModeIndex : 0});
    s.addField(SegmentedToggleField{QStringLiteral("triadFrame"), QStringLiteral("Triad Frame [W]"), kTriadLabels,
                                    m_session ? m_session->triadFrameIndex : 0});
    s.addField(NumericExprField{QStringLiteral("softRadiusMm"), QStringLiteral("Soft Sel [Alt+Whl]"), QStringLiteral("mm"),
                                0.0, 500.0, 5.0, m_session ? m_session->softSelectionRadiusMm : 0.0});
    s.addField(NumericExprField{QStringLiteral("deltaNormalMm"), QStringLiteral("Offset Along Normal"), QStringLiteral("mm"),
                                -500.0, 500.0, 2.0, m_deltaNormalMm});
    s.addField(CheckboxField{QStringLiteral("snapMagnet"), QStringLiteral("[G] Snap-to-Scan Magnet"),
                             m_session ? m_session->snapMagnetEnabled : false});
    s.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Cage Check"), m_metricSeverity, m_metricText});
    return s;
}

void SurfaceEditCageTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_session && !m_session->inSubDEditMode) m_session->beginNewSession(m_session->activeSubDName);
    m_metricText = m_session
        ? QStringLiteral("%1 quads · %2 verts · Self-Int: %3")
              .arg(m_session->activeCage.faceCount()).arg(m_session->activeCage.vertexCount())
              .arg(m_session->hasBlockingSelfIntersection() ? QStringLiteral("ERROR") : QStringLiteral("0"))
        : QStringLiteral("Edit Cage ready.");
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SurfaceEditCageTool::onEntityPicked(const PickHit& hit)
{
    if (!m_session || hit.entityId < 0) return;
    if (m_session->filterModeIndex == 1 || m_session->filterModeIndex == 0) {
        m_session->selectedVertices = {hit.entityId};
    }
    if (m_session->onSelectionChanged) m_session->onSelectionChanged();
}

void SurfaceEditCageTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (!m_session) return;
    bool ok = false;
    if (key == QLatin1String("filterMode")) m_session->filterModeIndex = SurfaceToolSession::parseChoiceIndex(value, kFilterLabels);
    else if (key == QLatin1String("triadFrame")) m_session->triadFrameIndex = SurfaceToolSession::parseChoiceIndex(value, kTriadLabels);
    else if (key == QLatin1String("softRadiusMm")) {
        const double r = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        if (ok) m_session->softSelectionRadiusMm = std::clamp(r, 0.0, 500.0);
    } else if (key == QLatin1String("deltaNormalMm")) {
        const double d = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        if (ok) m_deltaNormalMm = d;
    } else if (key == QLatin1String("snapMagnet")) {
        m_session->snapMagnetEnabled = SurfaceToolSession::parseBool(value, m_session->snapMagnetEnabled);
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary SurfaceEditCageTool::validate() const
{
    ValidationSummary vs;
    if (!m_session || m_session->activeCage.empty()) {
        vs.addDiagnostic(DiagnosticSeverity::Error, QStringLiteral("ERR_NO_CAGE"), QStringLiteral("No active Sub-D cage."));
        return vs;
    }
    if (m_session->hasBlockingSelfIntersection()) {
        vs.addDiagnostic(DiagnosticSeverity::Error, QStringLiteral("ERR_SUBD_SELF_INTERSECT"), m_metricText);
        return vs;
    }
    vs.addDiagnostic(DiagnosticSeverity::Info, QStringLiteral("OK"), m_metricText);
    return vs;
}

bool SurfaceEditCageTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceEditCageTool::commit()
{
    if (!m_session || m_session->activeCage.empty()) return nullptr;
    if (std::abs(m_deltaNormalMm) <= 1e-6) return std::make_unique<QUndoCommand>(QStringLiteral("Edit Cage"));
    const SubDCore::SubDCage before = m_session->activeCage;
    m_session->pushLocalUndoSnapshot();
    const auto prevV = m_session->activeCage.vertices();
    std::vector<int> targets = m_session->selectedVertices;
    if (targets.empty()) {
        for (int i = 0; i < static_cast<int>(m_session->activeCage.vertexCount()); ++i) targets.push_back(i);
    }
    for (int vi : targets) {
        if (vi >= 0 && vi < static_cast<int>(m_session->activeCage.vertexCount())) {
            m_session->activeCage.vertices()[static_cast<size_t>(vi)].z() += m_deltaNormalMm;
        }
    }
    m_session->checkCageSelfIntersection(&prevV);
    m_session->notifyPositionsChanged();
    return m_session->makeLocalCageUndoCommand(QStringLiteral("Edit Cage Offset"), before, m_session->activeCage);
}

void SurfaceEditCageTool::onCancel() {}

// === 2. SurfaceQuadDrawTool ===
SurfaceQuadDrawTool::SurfaceQuadDrawTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceQuadDrawTool::descriptor() const
{
    CommandDescriptor d;
    d.id = QStringLiteral("surf.quad_draw");
    d.label = QStringLiteral("Quad Draw");
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = QStringLiteral("Sub-D Model");
    d.iconPath = QStringLiteral("sf_quad_draw");
    d.tooltip = QStringLiteral("Draw quads directly on scan mesh or Wrap Around cylinder");
    return d;
}

PropertySchema SurfaceQuadDrawTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Mode"), kQuadDrawModes, m_mode});
    s.addField(NumericExprField{QStringLiteral("weldTolMm"), QStringLiteral("Auto-Weld Tol"), QStringLiteral("mm"), 0.1, 20.0, 0.5, m_weldTolMm});
    s.addField(NumericExprField{QStringLiteral("wrapRadiusMm"), QStringLiteral("Tube Radius"), QStringLiteral("mm"), 5.0, 200.0, 2.0, m_wrapRadiusMm});
    s.addField(NumericExprField{QStringLiteral("wrapLengthMm"), QStringLiteral("Wrap Length"), QStringLiteral("mm"), 20.0, 1000.0, 10.0, m_wrapLengthMm});
    s.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Quad Draw"), m_metricSeverity, m_metricText});
    return s;
}

void SurfaceQuadDrawTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_pickedPts.clear();
    m_metricText = QStringLiteral("Pick 4 points on scan to add quad, or switch to Wrap Around Tube.");
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SurfaceQuadDrawTool::onEntityPicked(const PickHit& hit)
{
    m_pickedPts.emplace_back(hit.worldX, hit.worldY, hit.worldZ);
    m_metricText = QStringLiteral("Picked %1 / 4 corner points").arg(m_pickedPts.size());
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SurfaceQuadDrawTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("mode")) m_mode = SurfaceToolSession::parseChoiceIndex(value, kQuadDrawModes);
    else if (key == QLatin1String("weldTolMm")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok); if (ok) m_weldTolMm = v; }
    else if (key == QLatin1String("wrapRadiusMm")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok); if (ok) m_wrapRadiusMm = v; }
    else if (key == QLatin1String("wrapLengthMm")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok); if (ok) m_wrapLengthMm = v; }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary SurfaceQuadDrawTool::validate() const
{
    ValidationSummary vs;
    const bool ready = (m_mode == 1) || (m_pickedPts.size() >= 4ULL);
    if (!ready) {
        vs.addDiagnostic(DiagnosticSeverity::Error, QStringLiteral("ERR_NEED_4_PTS"), m_metricText);
        return vs;
    }
    vs.addDiagnostic(DiagnosticSeverity::Info, QStringLiteral("OK"), QStringLiteral("Ready to commit Quad Draw."));
    return vs;
}

bool SurfaceQuadDrawTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceQuadDrawTool::commit()
{
    if (!m_session || !validate().valid) return nullptr;
    const SubDCore::SubDCage before = m_session->activeCage;
    m_session->pushLocalUndoSnapshot();
    if (m_mode == 1) {
        const std::vector<Eigen::Vector3d> spine = {
            Eigen::Vector3d(0.0, 0.0, 0.0),
            Eigen::Vector3d(0.0, 0.0, m_wrapLengthMm)
        };
        m_session->activeCage = SubDCore::SubDTopologyOps::wrapAroundCylinder(spine, m_wrapRadiusMm, 8, 6, 2.0);
    } else {
        const std::array<Eigen::Vector3d, 4> pts = {m_pickedPts[0], m_pickedPts[1], m_pickedPts[2], m_pickedPts[3]};
        SubDCore::SubDTopologyOps::quadDrawAddQuad(m_session->activeCage, pts, Eigen::Vector3d::UnitZ(), m_weldTolMm);
    }
    m_session->checkCageSelfIntersection();
    m_session->notifyTopologyChanged();
    return m_session->makeLocalCageUndoCommand(QStringLiteral("Quad Draw"), before, m_session->activeCage);
}

void SurfaceQuadDrawTool::onCancel() { m_pickedPts.clear(); }

// === 3. SurfaceLoopKnifeTool ===
SurfaceLoopKnifeTool::SurfaceLoopKnifeTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceLoopKnifeTool::descriptor() const
{
    CommandDescriptor d;
    d.id = QStringLiteral("surf.loop_knife");
    d.label = QStringLiteral("Loop / Knife");
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = QStringLiteral("Sub-D Model");
    d.iconPath = QStringLiteral("sf_loop_knife");
    d.tooltip = QStringLiteral("Insert Edge Loop (50% snap), Offset Loop, Knife Split, or Chamfer Edge");
    return d;
}

PropertySchema SurfaceLoopKnifeTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("opMode"), QStringLiteral("Operation"), kLoopKnifeModes, m_opMode});
    s.addField(NumericExprField{QStringLiteral("slideRatio"), QStringLiteral("Slide Ratio"), QStringLiteral(""), 0.05, 0.95, 0.05, m_slideRatio});
    s.addField(CheckboxField{QStringLiteral("snapMidpoint"), QStringLiteral("Snap Midpoint (50%)"), m_snapMidpoint});
    s.addField(NumericExprField{QStringLiteral("widthMm"), QStringLiteral("Offset / Chamfer"), QStringLiteral("mm"), 0.5, 80.0, 1.0, m_widthMm});
    s.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Topology"), m_metricSeverity, m_metricText});
    return s;
}

void SurfaceLoopKnifeTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_metricText = QStringLiteral("Select edge(s) or apply on first quad edge.");
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SurfaceLoopKnifeTool::onEntityPicked(const PickHit&) {}

void SurfaceLoopKnifeTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("opMode")) m_opMode = SurfaceToolSession::parseChoiceIndex(value, kLoopKnifeModes);
    else if (key == QLatin1String("slideRatio")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral(""), ok); if (ok) m_slideRatio = std::clamp(v, 0.05, 0.95); }
    else if (key == QLatin1String("snapMidpoint")) m_snapMidpoint = SurfaceToolSession::parseBool(value, m_snapMidpoint);
    else if (key == QLatin1String("widthMm")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok); if (ok) m_widthMm = v; }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary SurfaceLoopKnifeTool::validate() const
{
    ValidationSummary vs;
    if (!m_session || m_session->activeCage.empty() || m_session->activeCage.faceCount() == 0) {
        vs.addDiagnostic(DiagnosticSeverity::Error, QStringLiteral("ERR_NO_CAGE"), QStringLiteral("Empty cage."));
        return vs;
    }
    vs.addDiagnostic(DiagnosticSeverity::Info, QStringLiteral("OK"),
                     QStringLiteral("Ready for %1.").arg(kLoopKnifeModes[m_opMode]));
    return vs;
}

bool SurfaceLoopKnifeTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceLoopKnifeTool::commit()
{
    if (!validate().valid) return nullptr;
    const SubDCore::SubDCage before = m_session->activeCage;
    std::vector<SubDCore::EdgePair> edges = m_session->selectedEdges;
    if (edges.empty() && !m_session->activeCage.faces().empty() && m_session->activeCage.faces()[0].size() >= 2ULL) {
        edges.emplace_back(m_session->activeCage.faces()[0][0], m_session->activeCage.faces()[0][1]);
    }
    if (edges.empty()) return nullptr;
    m_session->pushLocalUndoSnapshot();
    SubDCore::TopoOpResult res;
    if (m_opMode == 0) {
        SubDCore::InsertLoopOptions lo;
        lo.slideRatio = m_slideRatio;
        lo.snapMidpoint = m_snapMidpoint;
        res = SubDCore::SubDTopologyOps::insertEdgeLoop(m_session->activeCage, edges[0].first, edges[0].second, lo);
    } else if (m_opMode == 1) {
        res = SubDCore::SubDTopologyOps::offsetEdgeLoop(m_session->activeCage, edges, m_widthMm);
    } else {
        res = SubDCore::SubDTopologyOps::chamferEdges(m_session->activeCage, edges, m_widthMm, 1);
    }
    if (!res.ok) {
        m_session->activeCage = before;
        m_metricSeverity = DiagnosticSeverity::Error;
        m_metricText = QString::fromStdString(res.errorMessage);
        return nullptr;
    }
    m_session->checkCageSelfIntersection();
    m_session->notifyTopologyChanged();
    return m_session->makeLocalCageUndoCommand(kLoopKnifeModes[m_opMode], before, m_session->activeCage);
}

void SurfaceLoopKnifeTool::onCancel() {}

// === 4. SurfaceBridgeFillTool ===
SurfaceBridgeFillTool::SurfaceBridgeFillTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceBridgeFillTool::descriptor() const
{
    CommandDescriptor d;
    d.id = QStringLiteral("surf.bridge_fill");
    d.label = QStringLiteral("Bridge / Fill [B]");
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = QStringLiteral("Sub-D Model");
    d.iconPath = QStringLiteral("sf_bridge_fill");
    d.tooltip = QStringLiteral("Context-aware Bridge, Quad Fill, Merge, Subdivide, Dissolve, or Flip Normals");
    return d;
}

PropertySchema SurfaceBridgeFillTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("action"), QStringLiteral("Action"), kBridgeActions, m_action});
    s.addField(NumericExprField{QStringLiteral("segments"), QStringLiteral("Bridge Spans"), QStringLiteral(""), 1.0, 12.0, 1.0, static_cast<double>(m_segments)});
    s.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Status"), m_metricSeverity, m_metricText});
    return s;
}

void SurfaceBridgeFillTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_metricText = QStringLiteral("Ready to run %1.").arg(kBridgeActions[m_action]);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SurfaceBridgeFillTool::onEntityPicked(const PickHit&) {}

void SurfaceBridgeFillTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("action")) m_action = SurfaceToolSession::parseChoiceIndex(value, kBridgeActions);
    else if (key == QLatin1String("segments")) {
        const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral(""), ok);
        if (ok) m_segments = std::clamp(static_cast<int>(std::llround(v)), 1, 12);
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary SurfaceBridgeFillTool::validate() const
{
    ValidationSummary vs;
    if (!m_session || m_session->activeCage.empty()) {
        vs.addDiagnostic(DiagnosticSeverity::Error, QStringLiteral("ERR_NO_CAGE"), QStringLiteral("No active cage."));
        return vs;
    }
    vs.addDiagnostic(DiagnosticSeverity::Info, QStringLiteral("OK"),
                     QStringLiteral("Ready: %1").arg(kBridgeActions[m_action]));
    return vs;
}

bool SurfaceBridgeFillTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceBridgeFillTool::commit()
{
    if (!validate().valid) return nullptr;
    const SubDCore::SubDCage before = m_session->activeCage;
    m_session->pushLocalUndoSnapshot();
    SubDCore::TopoOpResult res;
    if (m_action == 0) {
        std::vector<int> faces = m_session->selectedFaces;
        if (faces.empty()) faces.push_back(0);
        res = SubDCore::SubDTopologyOps::subdivideSelection(m_session->activeCage, faces);
    } else if (m_action == 1) {
        SubDCore::CageSelectionSet sel{m_session->selectedVertices, m_session->selectedEdges, m_session->selectedFaces};
        res = SubDCore::SubDTopologyOps::dissolveSelection(m_session->activeCage, sel);
    } else if (m_action == 2) {
        SubDCore::CageSelectionSet sel{m_session->selectedVertices, m_session->selectedEdges, m_session->selectedFaces};
        res = SubDCore::SubDTopologyOps::deleteSelection(m_session->activeCage, sel);
    } else if (m_action == 3) {
        res = SubDCore::SubDTopologyOps::mergeVertices(m_session->activeCage, m_session->selectedVertices, SubDCore::MergeMode::Center);
    } else {
        res = SubDCore::SubDTopologyOps::flipNormals(m_session->activeCage, m_session->selectedFaces);
    }
    if (!res.ok) {
        m_session->activeCage = before;
        m_metricSeverity = DiagnosticSeverity::Error;
        m_metricText = QString::fromStdString(res.errorMessage);
        return nullptr;
    }
    m_session->checkCageSelfIntersection();
    m_session->notifyTopologyChanged();
    return m_session->makeLocalCageUndoCommand(kBridgeActions[m_action], before, m_session->activeCage);
}

void SurfaceBridgeFillTool::onCancel() {}

// === 5. SurfaceReturnFlangeTool (INS-SF-02/F05) ===
SurfaceReturnFlangeTool::SurfaceReturnFlangeTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceReturnFlangeTool::descriptor() const
{
    CommandDescriptor d;
    d.id = QStringLiteral("surf.return_flange");
    d.label = QStringLiteral("Return Flange (15-25 mm)");
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = QStringLiteral("Sub-D Model");
    d.iconPath = QStringLiteral("sf_return_flange");
    d.tooltip = QStringLiteral("Fold mounting return flange along open Sub-D border tagged SubDFlange");
    return d;
}

PropertySchema SurfaceReturnFlangeTool::propertySchema() const
{
    PropertySchema s;
    s.addField(NumericExprField{QStringLiteral("widthMm"), QStringLiteral("Flange Width"), QStringLiteral("mm"), 3.0, 120.0, 2.5, m_widthMm});
    s.addField(NumericExprField{QStringLiteral("foldAngleDeg"), QStringLiteral("Fold Angle"), QStringLiteral("deg"), 15.0, 165.0, 5.0, m_foldAngleDeg});
    s.addField(CheckboxField{QStringLiteral("foldInward"), QStringLiteral("Fold Inward"), m_foldInward});
    s.addField(NumericExprField{QStringLiteral("creasePct"), QStringLiteral("Bend Crease"), QStringLiteral("%"), 0.0, 100.0, 10.0, m_creasePct});
    s.addField(CheckboxField{QStringLiteral("draftSafe"), QStringLiteral("Draft-Safe Alignment (+Z)"), m_draftSafe});
    s.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Flange"), m_metricSeverity, m_metricText});
    return s;
}

void SurfaceReturnFlangeTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_metricText = QStringLiteral("Width %1 mm · %2 deg · Tag SubDFlange").arg(m_widthMm, 0, 'f', 1).arg(m_foldAngleDeg, 0, 'f', 0);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SurfaceReturnFlangeTool::onEntityPicked(const PickHit&) {}

void SurfaceReturnFlangeTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("widthMm")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok); if (ok) m_widthMm = v; }
    else if (key == QLatin1String("foldAngleDeg")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("deg"), ok); if (ok) m_foldAngleDeg = v; }
    else if (key == QLatin1String("foldInward")) m_foldInward = SurfaceToolSession::parseBool(value, m_foldInward);
    else if (key == QLatin1String("creasePct")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral(""), ok); if (ok) m_creasePct = std::clamp(v, 0.0, 100.0); }
    else if (key == QLatin1String("draftSafe")) m_draftSafe = SurfaceToolSession::parseBool(value, m_draftSafe);
    m_metricText = QStringLiteral("Width %1 mm · %2 deg · Tag SubDFlange").arg(m_widthMm, 0, 'f', 1).arg(m_foldAngleDeg, 0, 'f', 0);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary SurfaceReturnFlangeTool::validate() const
{
    ValidationSummary vs;
    if (!m_session || m_session->activeCage.empty() || m_widthMm < 3.0) {
        vs.addDiagnostic(DiagnosticSeverity::Error, QStringLiteral("ERR_FLANGE"),
                         QStringLiteral("Valid open Sub-D border required."));
        return vs;
    }
    vs.addDiagnostic(DiagnosticSeverity::Info, QStringLiteral("OK"), m_metricText);
    return vs;
}

bool SurfaceReturnFlangeTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceReturnFlangeTool::commit()
{
    if (!validate().valid) return nullptr;
    std::vector<SubDCore::EdgePair> border = m_session->selectedEdges;
    if (border.empty()) border = collectOpenBoundaryEdges(m_session->activeCage);
    if (border.empty()) return nullptr;
    const SubDCore::SubDCage before = m_session->activeCage;
    m_session->pushLocalUndoSnapshot();
    SubDCore::ReturnFlangeOptions opts;
    opts.flangeWidthMm = m_widthMm;
    opts.foldAngleDeg = m_foldAngleDeg;
    opts.foldInward = m_foldInward;
    opts.bendCreasePercent = m_creasePct;
    opts.draftSafeAlign = m_draftSafe;
    opts.tagAsSubDFlange = true;
    const auto res = SubDCore::SubDTopologyOps::buildReturnFlange(m_session->activeCage, border, opts);
    if (!res.ok) {
        m_session->activeCage = before;
        m_metricSeverity = DiagnosticSeverity::Error;
        m_metricText = QString::fromStdString(res.errorMessage);
        return nullptr;
    }
    m_session->checkCageSelfIntersection();
    m_session->notifyTopologyChanged();
    return m_session->makeLocalCageUndoCommand(QStringLiteral("Return Flange"), before, m_session->activeCage);
}

void SurfaceReturnFlangeTool::onCancel() {}

} // namespace TubeCAD::App
