// libs/TubeCAD.App/tools/surface/SurfaceShapeGuideTools.cpp
// Implements Crease Brush [C], Live Symmetry [M] & Flatten/Pin/CAD Match (INS-SF-02/F06..F08).
#include "surface/SurfaceModelAndShapeTools.h"

#include <TubeCAD/SurfaceBRep/OcctCadBoundaryMatcher.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepTools.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopoDS.hxx>

#include <algorithm>
#include <limits>
#include <map>
#include <unordered_map>
#include <unordered_set>

namespace TubeCAD::App {

namespace {

const QStringList kCreasePresets = {QStringLiteral("0% Smooth"), QStringLiteral("30% Soft"), QStringLiteral("60% Crisp"), QStringLiteral("100% Hard")};
const double kCreaseValues[4] = {0.0, 30.0, 60.0, 100.0};
const QStringList kSymPlanes = {QStringLiteral("YZ (X = 0)"), QStringLiteral("XZ (Y = 0)"), QStringLiteral("XY (Z = 0)")};
const QStringList kFlatPinModes = {QStringLiteral("Flatten (SubDFlatPad)"), QStringLiteral("Pin Zone (Purple)"), QStringLiteral("Free-Pull Zone"), QStringLiteral("Clear Zone"), QStringLiteral("CAD Match G0/G1")};
const QStringList kFlatPlanes = {QStringLiteral("Best-Fit Plane"), QStringLiteral("World X"), QStringLiteral("World Y"), QStringLiteral("World Z")};

std::vector<int> extractOpenBorderChain(const SubDCore::SubDCage& cage, const std::vector<int>& preferredVerts)
{
    std::map<std::pair<int, int>, int> edgeUse;
    for (const auto& f : cage.faces()) {
        const size_t n = f.size();
        for (size_t i = 0; i < n; ++i) {
            const int a = f[i], b = f[(i + 1) % n];
            edgeUse[{std::min(a, b), std::max(a, b)}]++;
        }
    }
    std::unordered_map<int, std::vector<int>> adj;
    for (const auto& [e, cnt] : edgeUse) {
        if (cnt == 1) {
            adj[e.first].push_back(e.second);
            adj[e.second].push_back(e.first);
        }
    }
    if (adj.empty()) return {};
    std::unordered_set<int> prefSet(preferredVerts.begin(), preferredVerts.end());
    int startV = adj.begin()->first;
    for (const auto& [v, nb] : adj) {
        if (prefSet.count(v)) { startV = v; break; }
        if (nb.size() == 1ULL) startV = v;
    }
    std::vector<int> chain;
    std::unordered_set<int> vis;
    int cur = startV;
    while (cur >= 0 && !vis.count(cur)) {
        vis.insert(cur);
        chain.push_back(cur);
        int nextV = -1;
        for (int nb : adj[cur]) {
            if (!vis.count(nb)) { nextV = nb; break; }
        }
        cur = nextV;
    }
    return chain;
}

bool findNearestCadEdgeAndFace(const Model::PartDocument* doc, const Eigen::Vector3d& queryPt,
                               TopoDS_Edge& outEdge, TopoDS_Face& outFace)
{
    if (!doc) return false;
    double bestDist2 = std::numeric_limits<double>::max();
    bool found = false;
    for (const auto& body : doc->bodyRegistry().activeBodies()) {
        if (body.shape.IsNull()) continue;
        TopTools_IndexedDataMapOfShapeListOfShape edgeToFaces;
        TopExp::MapShapesAndAncestors(body.shape, TopAbs_EDGE, TopAbs_FACE, edgeToFaces);
        for (int ei = 1; ei <= edgeToFaces.Extent(); ++ei) {
            const TopoDS_Edge edge = TopoDS::Edge(edgeToFaces.FindKey(ei));
            if (edge.IsNull()) continue;
            BRepAdaptor_Curve crv(edge);
            const double uMid = 0.5 * (crv.FirstParameter() + crv.LastParameter());
            const gp_Pnt mid = crv.Value(uMid);
            const double d2 = (Eigen::Vector3d(mid.X(), mid.Y(), mid.Z()) - queryPt).squaredNorm();
            if (d2 < bestDist2) {
                bestDist2 = d2;
                outEdge = edge;
                const auto& flist = edgeToFaces.FindFromIndex(ei);
                outFace = flist.IsEmpty() ? TopoDS_Face() : TopoDS::Face(flist.First());
                found = true;
            }
        }
    }
    return found;
}

} // namespace

// === 6. SurfaceCreaseBrushTool (INS-SF-02/F06) ===
SurfaceCreaseBrushTool::SurfaceCreaseBrushTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceCreaseBrushTool::descriptor() const
{
    CommandDescriptor d;
    d.id = QStringLiteral("surf.crease_brush");
    d.label = QStringLiteral("Crease Brush [C]");
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = QStringLiteral("Shape & Guide");
    d.iconPath = QStringLiteral("sf_crease_brush");
    d.tooltip = QStringLiteral("Paint semi-sharp crease weight (0/30/60/100%) with Auto-Fade Dart Tips");
    return d;
}

PropertySchema SurfaceCreaseBrushTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("preset"), QStringLiteral("Crease Weight"), kCreasePresets, m_presetIdx});
    s.addField(CheckboxField{QStringLiteral("autoFade"), QStringLiteral("Auto-Fade Dart Tips (10->3->1->0)"), m_autoFadeDarts});
    s.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Crease"), m_metricSeverity, m_metricText});
    return s;
}

void SurfaceCreaseBrushTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_metricText = QStringLiteral("Weight %1 · Auto-Fade Dart %2")
        .arg(kCreasePresets[m_presetIdx], m_autoFadeDarts ? QStringLiteral("ON") : QStringLiteral("OFF"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SurfaceCreaseBrushTool::onEntityPicked(const PickHit&) {}

void SurfaceCreaseBrushTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("preset")) m_presetIdx = SurfaceToolSession::parseChoiceIndex(value, kCreasePresets);
    else if (key == QLatin1String("autoFade")) m_autoFadeDarts = SurfaceToolSession::parseBool(value, m_autoFadeDarts);
    m_metricText = QStringLiteral("Weight %1 · Auto-Fade Dart %2")
        .arg(kCreasePresets[m_presetIdx], m_autoFadeDarts ? QStringLiteral("ON") : QStringLiteral("OFF"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary SurfaceCreaseBrushTool::validate() const
{
    ValidationSummary vs;
    if (!m_session || m_session->activeCage.empty()) {
        vs.addDiagnostic(DiagnosticSeverity::Error, QStringLiteral("ERR_NO_CAGE"), QStringLiteral("No active Sub-D cage."));
        return vs;
    }
    vs.addDiagnostic(DiagnosticSeverity::Info, QStringLiteral("OK"), m_metricText);
    return vs;
}

bool SurfaceCreaseBrushTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceCreaseBrushTool::commit()
{
    if (!validate().valid) return nullptr;
    std::vector<SubDCore::EdgePair> edges = m_session->selectedEdges;
    if (edges.empty() && !m_session->activeCage.faces().empty() && m_session->activeCage.faces()[0].size() >= 2ULL) {
        edges.emplace_back(m_session->activeCage.faces()[0][0], m_session->activeCage.faces()[0][1]);
    }
    if (edges.empty()) return nullptr;
    const SubDCore::SubDCage before = m_session->activeCage;
    m_session->pushLocalUndoSnapshot();
    const auto res = SubDCore::SubDTopologyOps::paintCrease(
        m_session->activeCage, edges, kCreaseValues[m_presetIdx], m_autoFadeDarts);
    if (!res.ok) {
        m_session->activeCage = before;
        return nullptr;
    }
    m_session->notifyTopologyChanged();
    return m_session->makeLocalCageUndoCommand(QStringLiteral("Crease Brush"), before, m_session->activeCage);
}

void SurfaceCreaseBrushTool::onCancel() {}

// === 7. SurfaceLiveSymmetryTool (INS-SF-02/F07) ===
SurfaceLiveSymmetryTool::SurfaceLiveSymmetryTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceLiveSymmetryTool::descriptor() const
{
    CommandDescriptor d;
    d.id = QStringLiteral("surf.live_symmetry");
    d.label = QStringLiteral("Live Symmetry [M]");
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = QStringLiteral("Shape & Guide");
    d.iconPath = QStringLiteral("sf_live_symmetry");
    d.tooltip = QStringLiteral("Real-time symmetry across ICP/Datum plane with auto-weld <= 0.5 mm and G1 lock");
    return d;
}

PropertySchema SurfaceLiveSymmetryTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("plane"), QStringLiteral("Symmetry Plane"), kSymPlanes, m_planeIdx});
    s.addField(NumericExprField{QStringLiteral("weldTolMm"), QStringLiteral("Auto-Weld Tol"), QStringLiteral("mm"), 0.05, 5.0, 0.1, m_weldTolMm});
    s.addField(CheckboxField{QStringLiteral("lockG1"), QStringLiteral("Lock G1 Across Plane (<= 0.1 deg)"), m_lockG1});
    s.addField(CheckboxField{QStringLiteral("keepBoth"), QStringLiteral("Keep Both Halves on Disable"), m_keepBothOnDisable});
    s.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Symmetry"), m_metricSeverity, m_metricText});
    return s;
}

void SurfaceLiveSymmetryTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_metricText = QStringLiteral("Plane %1 · Weld <= %2 mm · G1 Lock")
        .arg(kSymPlanes[m_planeIdx]).arg(m_weldTolMm, 0, 'f', 2);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SurfaceLiveSymmetryTool::onEntityPicked(const PickHit&) {}

void SurfaceLiveSymmetryTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("plane")) m_planeIdx = SurfaceToolSession::parseChoiceIndex(value, kSymPlanes);
    else if (key == QLatin1String("weldTolMm")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok); if (ok) m_weldTolMm = v; }
    else if (key == QLatin1String("lockG1")) m_lockG1 = SurfaceToolSession::parseBool(value, m_lockG1);
    else if (key == QLatin1String("keepBoth")) m_keepBothOnDisable = SurfaceToolSession::parseBool(value, m_keepBothOnDisable);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary SurfaceLiveSymmetryTool::validate() const
{
    ValidationSummary vs;
    if (!m_session || m_session->activeCage.empty()) {
        vs.addDiagnostic(DiagnosticSeverity::Error, QStringLiteral("ERR_NO_CAGE"), QStringLiteral("No active Sub-D cage."));
        return vs;
    }
    vs.addDiagnostic(DiagnosticSeverity::Info, QStringLiteral("OK"), m_metricText);
    return vs;
}

bool SurfaceLiveSymmetryTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceLiveSymmetryTool::commit()
{
    if (!validate().valid) return nullptr;
    const SubDCore::SubDCage before = m_session->activeCage;
    m_session->pushLocalUndoSnapshot();
    SubDCore::SymmetryPlaneSpec spec;
    spec.origin = Eigen::Vector3d::Zero();
    spec.normal = (m_planeIdx == 1) ? Eigen::Vector3d::UnitY()
                : (m_planeIdx == 2) ? Eigen::Vector3d::UnitZ()
                                    : Eigen::Vector3d::UnitX();
    spec.weldToleranceMm = m_weldTolMm;
    spec.lockG1Tangent = m_lockG1;
    const auto res = SubDCore::SubDSymmetryOps::applyLiveSymmetry(m_session->activeCage, spec);
    if (!res.ok) {
        m_session->activeCage = before;
        m_metricSeverity = DiagnosticSeverity::Error;
        m_metricText = QString::fromStdString(res.errorMessage);
        return nullptr;
    }
    m_session->activeCage = res.symmetricCage;
    m_session->symmetrySpec = spec;
    m_session->liveSymmetryActive = true;
    m_metricText = QStringLiteral("Welded %1 verts · G1 %2 deg")
        .arg(res.weldedVertexCount).arg(res.maxCenterlineG1Deg, 0, 'f', 3);
    m_session->checkCageSelfIntersection();
    m_session->notifyTopologyChanged();
    return m_session->makeLocalCageUndoCommand(QStringLiteral("Live Symmetry"), before, m_session->activeCage);
}

void SurfaceLiveSymmetryTool::onCancel() {}

// === 8. SurfaceFlattenPinMatchTool (INS-SF-02/F08) ===
SurfaceFlattenPinMatchTool::SurfaceFlattenPinMatchTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceFlattenPinMatchTool::descriptor() const
{
    CommandDescriptor d;
    d.id = QStringLiteral("surf.flatten_pin");
    d.label = QStringLiteral("Flatten / Pin / CAD Match");
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = QStringLiteral("Shape & Guide");
    d.iconPath = QStringLiteral("sf_flatten_pin");
    d.tooltip = QStringLiteral("Flatten SubDFlatPad (<= 0.01 mm), assign Pin / Free-Pull zones, or CAD Match G0/G1");
    return d;
}

PropertySchema SurfaceFlattenPinMatchTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Operation"), kFlatPinModes, m_modeIdx});
    s.addField(SegmentedToggleField{QStringLiteral("planeMode"), QStringLiteral("Flatten Plane"), kFlatPlanes, m_planeMode});
    s.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Zone / Flatness"), m_metricSeverity, m_metricText});
    return s;
}

void SurfaceFlattenPinMatchTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_metricText = QStringLiteral("Mode: %1").arg(kFlatPinModes[m_modeIdx]);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SurfaceFlattenPinMatchTool::onEntityPicked(const PickHit&) {}

void SurfaceFlattenPinMatchTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("mode")) m_modeIdx = SurfaceToolSession::parseChoiceIndex(value, kFlatPinModes);
    else if (key == QLatin1String("planeMode")) m_planeMode = SurfaceToolSession::parseChoiceIndex(value, kFlatPlanes);
    else if (key == QLatin1String("g1Continuous")) m_cadMatchG1 = SurfaceToolSession::parseBool(value, m_cadMatchG1);
    else if (key == QLatin1String("deleteAndKnit")) m_cadMatchKnit = SurfaceToolSession::parseBool(value, m_cadMatchKnit);
    m_metricText = QStringLiteral("Mode: %1").arg(kFlatPinModes[std::clamp(m_modeIdx, 0, static_cast<int>(kFlatPinModes.size()) - 1)]);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary SurfaceFlattenPinMatchTool::validate() const
{
    ValidationSummary vs;
    if (!m_session || m_session->activeCage.empty()) {
        vs.addDiagnostic(DiagnosticSeverity::Error, QStringLiteral("ERR_NO_CAGE"), QStringLiteral("No active Sub-D cage."));
        return vs;
    }
    vs.addDiagnostic(DiagnosticSeverity::Info, QStringLiteral("OK"), m_metricText);
    return vs;
}

bool SurfaceFlattenPinMatchTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceFlattenPinMatchTool::commit()
{
    if (!validate().valid) return nullptr;
    const SubDCore::SubDCage before = m_session->activeCage;
    m_session->pushLocalUndoSnapshot();
    if (m_modeIdx == 0) {
        std::vector<int> faces = m_session->selectedFaces;
        if (faces.empty() && m_session->activeCage.faceCount() > 0) faces.push_back(0);
        SubDCore::FlattenOptions fo;
        fo.mode = static_cast<SubDCore::FlattenPlaneMode>(std::clamp(m_planeMode, 0, 3));
        fo.tagAsSubDFlatPad = true;
        const auto res = SubDCore::SubDTopologyOps::flattenToPlane(m_session->activeCage, faces, fo);
        if (!res.ok) {
            m_session->activeCage = before;
            return nullptr;
        }
        m_metricText = QStringLiteral("SubDFlatPad flatness: %1 mm").arg(res.maxSignedDistAfterMm, 0, 'f', 4);
    } else if (m_modeIdx == 4) {
        const auto chain = extractOpenBorderChain(m_session->activeCage, m_session->selectedVertices);
        if (chain.size() < 2ULL) {
            m_session->activeCage = before;
            m_metricSeverity = DiagnosticSeverity::Warning;
            m_metricText = QStringLiteral("CAD Match requires an open Sub-D border (>= 2 vertices).");
            return nullptr;
        }
        Eigen::Vector3d chainMid = Eigen::Vector3d::Zero();
        for (int vi : chain) chainMid += m_session->activeCage.vertices()[static_cast<size_t>(vi)];
        chainMid /= static_cast<double>(chain.size());
        TopoDS_Edge targetEdge;
        TopoDS_Face targetFace;
        if (!findNearestCadEdgeAndFace(m_session->partDocument, chainMid, targetEdge, targetFace)) {
            m_session->activeCage = before;
            m_metricSeverity = DiagnosticSeverity::Warning;
            m_metricText = QStringLiteral("CAD Match: No active Solid/CAD body edge in document to match.");
            return nullptr;
        }
        SurfaceBRep::CadBoundaryMatchOptions mo;
        mo.continuity = (m_cadMatchG1 && !targetFace.IsNull())
            ? SurfaceBRep::CadMatchContinuity::G1 : SurfaceBRep::CadMatchContinuity::G0;
        const auto mRes = SurfaceBRep::OcctCadBoundaryMatcher::matchBoundaryG0G1(
            m_session->activeCage, chain, targetEdge, targetFace, mo);
        if (!mRes.ok) {
            m_session->activeCage = before;
            m_metricSeverity = DiagnosticSeverity::Error;
            m_metricText = QStringLiteral("CAD Match failed: %1").arg(QString::fromStdString(mRes.errorMessage));
            return nullptr;
        }
        m_session->activeCage = mRes.matchedCage;
        m_metricSeverity = (mRes.meetsG0Tol && (!m_cadMatchG1 || mRes.meetsG1Tol))
            ? DiagnosticSeverity::Info : DiagnosticSeverity::Warning;
        m_metricText = QStringLiteral("CAD Match (%1%2): G0 %3 mm · G1 %4 deg")
            .arg(m_cadMatchG1 ? QStringLiteral("G1") : QStringLiteral("G0"),
                 m_cadMatchKnit ? QStringLiteral(" + Knit") : QString())
            .arg(mRes.maxG0ErrorMm, 0, 'f', 3)
            .arg(mRes.maxG1AngleDeg, 0, 'f', 2);
    } else {
        std::vector<int> verts = m_session->selectedVertices;
        if (verts.empty() && m_session->activeCage.vertexCount() > 0) verts.push_back(0);
        for (int vi : verts) {
            if (m_modeIdx == 1) m_session->activeCage.setVertexPinned(vi, true);
            else if (m_modeIdx == 2) m_session->activeCage.setVertexFreePull(vi, true);
            else {
                m_session->activeCage.setVertexPinned(vi, false);
                m_session->activeCage.setVertexFreePull(vi, false);
            }
        }
        m_metricText = QStringLiteral("Pin: %1v · Free-Pull: %2v")
            .arg(m_session->activeCage.pinnedVertices().size())
            .arg(m_session->activeCage.freePullVertices().size());
    }
    m_session->notifyTopologyChanged();
    return m_session->makeLocalCageUndoCommand(kFlatPinModes[m_modeIdx], before, m_session->activeCage);
}

void SurfaceFlattenPinMatchTool::onCancel() {}

} // namespace TubeCAD::App
