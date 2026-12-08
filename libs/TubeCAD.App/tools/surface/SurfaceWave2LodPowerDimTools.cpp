// libs/TubeCAD.App/tools/surface/SurfaceWave2LodPowerDimTools.cpp
// Layer 4 headless implementations for SF-24 (Multi-Res Local-Frame Darboux LOD)
// and SF-31 (Power Shell 5.0 & Dimension-Driven Sub-D) — ZERO QtWidgets/VTK.
#include <surface/SurfaceWave2Tools.h>

#include <QStringList>

#include <algorithm>
#include <cmath>
#include <set>

namespace TubeCAD::App {
namespace {

CommandDescriptor makeLodDimDesc(const QString& id, const QString& label, const QString& group,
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

std::vector<int> collectFallbackVertices(const SurfaceToolSession& sess)
{
    if (sess.selectedVertices.size() >= 2ULL) return sess.selectedVertices;
    std::vector<int> out;
    std::set<int> seen;
    auto pushV = [&](int vi) {
        if (vi >= 0 && vi < static_cast<int>(sess.activeCage.vertexCount()) && seen.insert(vi).second) out.push_back(vi);
    };
    for (const auto& e : sess.selectedEdges) { pushV(e.first); pushV(e.second); }
    if (out.size() >= 2ULL) return out;
    const auto mask = sess.activeCage.computeBoundaryVertexMask();
    for (size_t i = 0; i < mask.size() && out.size() < 6ULL; ++i) { if (mask[i]) pushV(static_cast<int>(i)); }
    if (out.size() < 3ULL) { for (size_t i = 0; i < sess.activeCage.vertexCount() && out.size() < 4ULL; ++i) pushV(static_cast<int>(i)); }
    return out;
}

std::vector<SubDCore::EdgePair> collectFallbackEdges(const SurfaceToolSession& sess)
{
    if (sess.selectedEdges.size() >= 2ULL) return sess.selectedEdges;
    std::vector<SubDCore::EdgePair> out = sess.selectedEdges;
    std::set<std::pair<int, int>> seen;
    for (const auto& e : out) seen.insert({std::min(e.first, e.second), std::max(e.first, e.second)});
    auto addFace = [&](int fi) {
        if (fi < 0 || fi >= static_cast<int>(sess.activeCage.faceCount())) return;
        const auto& f = sess.activeCage.faces()[static_cast<size_t>(fi)];
        for (size_t i = 0; i < f.size(); ++i) {
            const int a = f[i], b = f[(i + 1) % f.size()];
            if (seen.insert({std::min(a, b), std::max(a, b)}).second) out.emplace_back(a, b);
        }
    };
    for (int fi : sess.selectedFaces) addFace(fi);
    for (int fi = 0; fi < static_cast<int>(sess.activeCage.faceCount()) && out.size() < 4ULL; ++fi) addFace(fi);
    return out;
}

} // namespace

// ============================================================================
// 3. SurfaceAlignGeomTool (SF-10: Collinear / Parallel / Perp / Equal Length)
// ============================================================================

SurfaceAlignGeomTool::SurfaceAlignGeomTool(std::shared_ptr<SurfaceToolSession> session, int modeIdx)
    : m_session(std::move(session)), m_modeIdx(std::clamp(modeIdx, 0, 3)) {}

CommandDescriptor SurfaceAlignGeomTool::descriptor() const
{
    return makeLodDimDesc(QStringLiteral("surf.wave2.align_collinear"), QStringLiteral("Align Collinear / Parallel / Equal Length"),
                          QStringLiteral("Shape & Guide"), QStringLiteral("sf_flatten_pin"),
                          QStringLiteral("SF-10: Align Sub-D vertices/edges Collinear, Parallel, Perpendicular, or Equal Length"));
}

PropertySchema SurfaceAlignGeomTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Align Mode"),
                                    {QStringLiteral("Collinear"), QStringLiteral("Parallel"),
                                     QStringLiteral("Perpendicular"), QStringLiteral("Equal Length")}, m_modeIdx});
    s.addField(CheckboxField{QStringLiteral("useEndpointsLine"), QStringLiteral("Endpoints Line (else PCA)"), m_useEndpointsLine});
    s.addField(CheckboxField{QStringLiteral("uniformSpacing"), QStringLiteral("Uniform Spacing"), m_uniformSpacing});
    s.addField(SegmentedToggleField{QStringLiteral("equalLengthMode"), QStringLiteral("Equal Length Target"),
                                    {QStringLiteral("Mean"), QStringLiteral("Reference First"), QStringLiteral("Target mm")}, m_equalModeIdx});
    s.addField(NumericExprField{QStringLiteral("targetLengthMm"), QStringLiteral("Target Length"), QStringLiteral("mm"), 0.1, 2000.0, 1.0, m_targetLengthMm});
    s.addField(CheckboxField{QStringLiteral("respectPinned"), QStringLiteral("Respect Pinned"), m_respectPinned});
    return s;
}

void SurfaceAlignGeomTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; m_lastDiagCode.clear(); m_metricSeverity = DiagnosticSeverity::Info;
    m_metricText = QStringLiteral("Align Geom ready (Pin & Symmetry protected).");
}

void SurfaceAlignGeomTool::onEntityPicked(const PickHit&) {}

void SurfaceAlignGeomTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("mode")) m_modeIdx = SurfaceToolSession::parseChoiceIndex(value, {QStringLiteral("Collinear"), QStringLiteral("Parallel"), QStringLiteral("Perpendicular"), QStringLiteral("EqualLength")});
    else if (key == QLatin1String("useEndpointsLine")) m_useEndpointsLine = SurfaceToolSession::parseBool(value, m_useEndpointsLine);
    else if (key == QLatin1String("uniformSpacing")) m_uniformSpacing = SurfaceToolSession::parseBool(value, m_uniformSpacing);
    else if (key == QLatin1String("equalLengthMode")) m_equalModeIdx = SurfaceToolSession::parseChoiceIndex(value, {QStringLiteral("Mean"), QStringLiteral("ReferenceFirst"), QStringLiteral("TargetMm")});
    else if (key == QLatin1String("targetLengthMm")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok); if (ok) m_targetLengthMm = v; }
    else if (key == QLatin1String("respectPinned")) m_respectPinned = SurfaceToolSession::parseBool(value, m_respectPinned);
    else if (key == QLatin1String("respectSymmetry")) m_respectSymmetry = SurfaceToolSession::parseBool(value, m_respectSymmetry);
}

ValidationSummary SurfaceAlignGeomTool::validate() const
{
    if (!m_session || m_session->activeCage.empty()) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_CAGE"), QStringLiteral("No active Sub-D cage."));
    }
    if (m_modeIdx == 3 && m_equalModeIdx == 2 && (!std::isfinite(m_targetLengthMm) || m_targetLengthMm <= 1e-6)) {
        return ValidationSummary::error(QStringLiteral("ERR_ALIGN_DEGENERATE_EDGE"), QStringLiteral("Target length must be > 0 mm."));
    }
    return ValidationSummary::ok();
}

bool SurfaceAlignGeomTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceAlignGeomTool::commit()
{
    const auto v = validate();
    if (!v.valid || !m_session) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_lastDiagCode = v.diagnostics.empty() ? QStringLiteral("ERR_ALIGN_INVALID") : v.diagnostics.front().code;
        m_metricText = v.diagnostics.empty() ? m_lastDiagCode : v.diagnostics.front().message;
        return nullptr;
    }

    SubDCore::SubDCage work = m_session->activeCage;
    SubDCore::AlignGeomResult res;
    const bool useSym = m_respectSymmetry && m_session->liveSymmetryActive && m_session->symmetrySpec.has_value();

    if (m_modeIdx == 0) {
        const auto verts = collectFallbackVertices(*m_session);
        SubDCore::AlignCollinearOptions ao;
        ao.useEndpointsLine = m_useEndpointsLine; ao.uniformSpacing = m_uniformSpacing;
        ao.respectPinned = m_respectPinned; ao.useSymmetryPlane = useSym;
        if (useSym) ao.symmetryPlane = *m_session->symmetrySpec;
        res = SubDCore::SubDAlignGeomOps::alignCollinear(work, verts, ao);
    } else {
        const auto edges = collectFallbackEdges(*m_session);
        SubDCore::AlignGeomOptions ao;
        ao.respectPinned = m_respectPinned; ao.useSymmetryPlane = useSym;
        if (useSym) ao.symmetryPlane = *m_session->symmetrySpec;
        if (m_modeIdx == 3) {
            res = SubDCore::SubDAlignGeomOps::alignEqualLength(
                work, edges, static_cast<SubDCore::EqualLengthMode>(std::clamp(m_equalModeIdx, 0, 2)), m_targetLengthMm, ao);
        } else if (edges.size() >= 2ULL) {
            std::vector<SubDCore::EdgePair> targets(edges.begin() + 1, edges.end());
            res = (m_modeIdx == 1)
                ? SubDCore::SubDAlignGeomOps::alignParallel(work, edges.front(), targets, ao)
                : SubDCore::SubDAlignGeomOps::alignPerpendicular(work, edges.front(), targets, ao);
        } else {
            res.ok = false; res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE";
            res.errorMessage = "Select at least 2 edges for Parallel/Perpendicular alignment.";
        }
    }

    if (!res.ok) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_lastDiagCode = QString::fromStdString(res.diagnosticCode);
        m_metricText = QStringLiteral("%1: %2").arg(m_lastDiagCode, QString::fromStdString(res.errorMessage));
        return nullptr;
    }

    const SubDCore::SubDCage before = m_session->activeCage;
    m_session->pushLocalUndoSnapshot();
    m_session->activeCage = std::move(work);
    m_session->checkCageSelfIntersection();
    m_session->notifyPositionsChanged();
    m_lastDiagCode.clear();
    m_metricSeverity = DiagnosticSeverity::Info;
    static const char* kModes[4] = {"Collinear", "Parallel", "Perpendicular", "Equal Length"};
    m_metricText = QStringLiteral("Align %1 OK: %2v \u00B7 err %3 mm / %4 deg")
        .arg(QString::fromLatin1(kModes[m_modeIdx])).arg(res.movedVertexCount)
        .arg(res.maxResidualMm, 0, 'f', 4).arg(res.maxAngleErrorDeg, 0, 'f', 3);
    return m_session->makeLocalCageUndoCommand(QStringLiteral("Align %1").arg(QString::fromLatin1(kModes[m_modeIdx])),
                                               before, m_session->activeCage);
}

void SurfaceAlignGeomTool::onCancel() {}

// ============================================================================
// 4. SurfaceMultiResLodTool (SF-24: Local-Frame Darboux LOD L0 <-> L1 <-> L2)
// ============================================================================

SurfaceMultiResLodTool::SurfaceMultiResLodTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session)) {}

CommandDescriptor SurfaceMultiResLodTool::descriptor() const
{
    return makeLodDimDesc(QStringLiteral("surf.wave2.bake_lod"), QStringLiteral("Bake into Multi-Res LOD (L1-L2 Local Frame)"),
                          QStringLiteral("Fit & Thicken"), QStringLiteral("sf_shrink_wrap"),
                          QStringLiteral("SF-24: Bake & switch Multi-Res Local-Frame Darboux LOD (L0 / L1 / L2)"));
}

PropertySchema SurfaceMultiResLodTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("action"), QStringLiteral("LOD Action"),
                                    {QStringLiteral("Bake Shrink Wrap"), QStringLiteral("Switch Level"), QStringLiteral("Clear LOD")}, m_actionIdx});
    s.addField(SegmentedToggleField{QStringLiteral("targetLevel"), QStringLiteral("LOD Level"),
                                    {QStringLiteral("L0"), QStringLiteral("L1"), QStringLiteral("L2")}, std::clamp(m_targetLevel, 0, 2)});
    s.addField(SliderField{QStringLiteral("smoothFitRatio"), QStringLiteral("Smooth <-> Fit"), 0.0, 1.0, m_smoothFitRatio});
    s.addField(NumericExprField{QStringLiteral("maxSearchDistMm"), QStringLiteral("Max Search Dist"), QStringLiteral("mm"), 2.0, 100.0, 1.0, m_maxSearchDistMm});
    return s;
}

void SurfaceMultiResLodTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; m_lastDiagCode.clear(); m_metricSeverity = DiagnosticSeverity::Info;
    m_metricText = QStringLiteral("Multi-Res Local-Frame LOD ready (L0/L1/L2, budget <= %1 quads).").arg(m_maxQuadBudget);
}

void SurfaceMultiResLodTool::onEntityPicked(const PickHit&) {}

void SurfaceMultiResLodTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    auto num = [&](const char* u) { return SurfaceToolSession::parseNumeric(value, QString::fromLatin1(u), ok); };
    if (key == QLatin1String("action")) m_actionIdx = SurfaceToolSession::parseChoiceIndex(value, {QStringLiteral("Bake"), QStringLiteral("Switch"), QStringLiteral("Clear")});
    else if (key == QLatin1String("targetLevel")) { const double v = num(""); if (ok) m_targetLevel = static_cast<int>(std::llround(v)); }
    else if (key == QLatin1String("maxQuadBudget")) { const double v = num(""); if (ok) m_maxQuadBudget = std::max(1, static_cast<int>(std::llround(v))); }
    else if (key == QLatin1String("smoothFitRatio")) { const double v = num(""); if (ok) m_smoothFitRatio = std::clamp(v, 0.0, 1.0); }
    else if (key == QLatin1String("maxSearchDistMm")) { const double v = num("mm"); if (ok) m_maxSearchDistMm = std::clamp(v, 2.0, 100.0); }
    else if (key == QLatin1String("respectPinFreePull")) m_respectPinFreePull = SurfaceToolSession::parseBool(value, m_respectPinFreePull);
    else if (key == QLatin1String("respectSymmetry")) m_respectSymmetry = SurfaceToolSession::parseBool(value, m_respectSymmetry);
}

ValidationSummary SurfaceMultiResLodTool::validate() const
{
    if (!m_session || m_session->activeCage.empty()) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_CAGE"), QStringLiteral("No active Sub-D cage."));
    }
    if (m_actionIdx == 2) return ValidationSummary::ok();
    if (m_targetLevel < 0 || m_targetLevel > SubDCore::MultiResLodOptions::kMaxAllowedLevel) {
        return ValidationSummary::error(QStringLiteral("ERR_LOD_FACE_BUDGET_EXCEEDED"),
                                        QStringLiteral("LOD level must be 0, 1, or 2 (SF-24b ceiling)."));
    }
    if (m_targetLevel > 0) {
        const size_t predicted = SubDCore::SubDMultiResLod::predictFaceCount(m_session->activeCage, m_targetLevel);
        if (predicted > static_cast<size_t>(m_maxQuadBudget)) {
            return ValidationSummary::error(QStringLiteral("ERR_LOD_FACE_BUDGET_EXCEEDED"),
                                            QStringLiteral("Predicted %1 quads exceeds budget %2.").arg(predicted).arg(m_maxQuadBudget));
        }
    }
    if (m_actionIdx == 0 && m_targetLevel > 0 && (!m_session->scanState || !m_session->scanState->bvh)) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_SCAN_MESH"), QStringLiteral("Load a Reference Scan STL before baking LOD."));
    }
    return ValidationSummary::ok();
}

bool SurfaceMultiResLodTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceMultiResLodTool::commit()
{
    const auto v = validate();
    if (!v.valid || !m_session) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_lastDiagCode = v.diagnostics.empty() ? QStringLiteral("ERR_LOD_INVALID") : v.diagnostics.front().code;
        m_metricText = v.diagnostics.empty() ? m_lastDiagCode : QStringLiteral("%1: %2").arg(m_lastDiagCode, v.diagnostics.front().message);
        return nullptr;
    }

    const SubDCore::SubDCage before = m_session->activeCage;
    if (m_actionIdx == 2) {
        if (m_session->wave2Ext.multiResLod.has_value()) {
            m_session->pushLocalUndoSnapshot();
            SubDCore::SubDMultiResLod::clearLod(*m_session->wave2Ext.multiResLod, 1);
            m_session->wave2Ext.multiResLod.reset();
        }
        m_session->lastLodResult = SubDCore::MultiResLodResult{};
        m_lastDiagCode.clear();
        m_metricSeverity = DiagnosticSeverity::Info;
        m_metricText = QStringLiteral("Cleared Multi-Res LOD back to L0 (%1 quads).").arg(m_session->activeCage.faceCount());
        return m_session->makeLocalCageUndoCommand(QStringLiteral("Clear Multi-Res LOD"), before, m_session->activeCage);
    }

    SubDCore::MultiResLodHierarchy lodWork;
    if (m_session->wave2Ext.multiResLod.has_value()) {
        lodWork = *m_session->wave2Ext.multiResLod;
        if (lodWork.baseCage.vertexCount() != m_session->activeCage.vertexCount() ||
            lodWork.baseCage.faceCount() != m_session->activeCage.faceCount()) lodWork.levels.clear();
    }
    lodWork.baseCage = m_session->activeCage;

    SubDCore::MultiResLodOptions lodOpts;
    lodOpts.maxQuadBudget = m_maxQuadBudget;
    SubDCore::MultiResLodResult res;

    if (m_actionIdx == 0 && m_targetLevel > 0) {
        SubDCore::ShrinkWrapOptions swOpts;
        swOpts.smoothFitRatio = m_smoothFitRatio;
        swOpts.maxSearchDistMm = m_maxSearchDistMm;
        swOpts.respectPinFreePull = m_respectPinFreePull;
        if (m_respectSymmetry && m_session->liveSymmetryActive && m_session->symmetrySpec.has_value()) {
            swOpts.useSymmetryPlane = true;
            swOpts.symmetryPlane = *m_session->symmetrySpec;
        }
        res = SubDCore::SubDMultiResLod::bakeShrinkWrapToLod(
            lodWork, m_targetLevel, m_session->scanState->bvh, swOpts, lodOpts);
    } else {
        lodWork.activeEditLevel = m_targetLevel;
        res = SubDCore::SubDMultiResLod::reconstructLevel(lodWork, m_targetLevel, lodOpts);
    }

    m_session->lastLodResult = res;
    if (!res.ok) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_lastDiagCode = QString::fromStdString(res.diagnosticCode);
        m_metricText = QStringLiteral("%1: %2").arg(m_lastDiagCode, QString::fromStdString(res.errorMessage));
        return nullptr;
    }

    m_session->pushLocalUndoSnapshot();
    lodWork.activeEditLevel = m_targetLevel;
    m_session->wave2Ext.multiResLod = std::move(lodWork);
    m_lastDiagCode.clear();
    m_metricSeverity = DiagnosticSeverity::Info;
    m_metricText = (m_actionIdx == 0 && m_targetLevel > 0)
        ? QStringLiteral("Multi-Res L%1 Baked: %2 quads \u00B7 %3 deltas \u00B7 RMS %4 -> %5 mm")
              .arg(m_targetLevel).arg(res.cage.faceCount()).arg(res.storedDeltaCount)
              .arg(res.rmsBeforeMm, 0, 'f', 3).arg(res.rmsAfterMm, 0, 'f', 3)
        : QStringLiteral("Multi-Res LOD active: L%1 (%2 quads \u00B7 %3 deltas)")
              .arg(m_targetLevel).arg(res.cage.faceCount()).arg(res.storedDeltaCount);
    return m_session->makeLocalCageUndoCommand(QStringLiteral("Multi-Res LOD L%1").arg(m_targetLevel), before, m_session->activeCage);
}

void SurfaceMultiResLodTool::onCancel() {}

// ============================================================================
// 5. SurfacePowerShellAndDimTool (SF-31: Power Shell 5.0 & Dimension-Driven Sub-D)
// ============================================================================

SurfacePowerShellAndDimTool::SurfacePowerShellAndDimTool(std::shared_ptr<SurfaceToolSession> session, int toolModeIdx)
    : m_session(std::move(session)), m_toolModeIdx(std::clamp(toolModeIdx, 0, 1)) {}

CommandDescriptor SurfacePowerShellAndDimTool::descriptor() const
{
    return makeLodDimDesc(QStringLiteral("surf.wave2.dimension_subd"), QStringLiteral("Dimension-Driven Sub-D / Power Shell 5.0"),
                          QStringLiteral("Fit & Thicken"), QStringLiteral("sf_thicken"),
                          QStringLiteral("SF-31: Variable-t Power Shell 5.0 with Multi-Face Piercing & Dimension-Driven Sub-D"));
}

PropertySchema SurfacePowerShellAndDimTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("toolMode"), QStringLiteral("Mode"),
                                    {QStringLiteral("Power Shell 5.0"), QStringLiteral("Sub-D Dimensions")}, m_toolModeIdx});
    s.addField(NumericExprField{QStringLiteral("thicknessMm"), QStringLiteral("Base Thickness"), QStringLiteral("mm"), 0.4, 25.0, 0.25, m_thicknessMm});
    s.addField(NumericExprField{QStringLiteral("secondaryThicknessMm"), QStringLiteral("Region #1 Thickness"), QStringLiteral("mm"), 0.4, 25.0, 0.25, m_secondaryThicknessMm});
    s.addField(CheckboxField{QStringLiteral("useVariableThickness"), QStringLiteral("Variable-t Region #1"), m_useVariableThickness});
    s.addField(CheckboxField{QStringLiteral("pierceSelectedFaces"), QStringLiteral("Pierce Selected Faces"), m_pierceSelectedFaces});
    s.addField(CheckboxField{QStringLiteral("enableLocalPinchRelief"), QStringLiteral("Auto-Relief (OuterSkin <= 0.02 mm)"), m_enableLocalPinchRelief});
    return s;
}

void SurfacePowerShellAndDimTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; m_lastDiagCode.clear(); m_metricSeverity = DiagnosticSeverity::Info;
    if (m_session && m_session->wave2Ext.powerShellOptions.has_value()) {
        const auto& ps = *m_session->wave2Ext.powerShellOptions;
        m_thicknessMm = ps.baseOptions.thicknessMm;
        m_inward = ps.baseOptions.inward;
        m_rimProfileIdx = static_cast<int>(ps.baseOptions.rimProfile);
        m_moldOffsetMm = ps.baseOptions.moldClearanceOffsetMm;
        m_enableLocalPinchRelief = ps.enableLocalPinchRelief;
    }
    m_metricText = (m_toolModeIdx == 0) ? QStringLiteral("Power Shell 5.0 ready.") : QStringLiteral("Sub-D Dimension Solver ready.");
}

void SurfacePowerShellAndDimTool::onEntityPicked(const PickHit&) {}

void SurfacePowerShellAndDimTool::setDimensionConstraints(const std::vector<SubDCore::SubDDimensionConstraint>& constraints)
{
    m_explicitConstraints = constraints;
    m_hasExplicitConstraints = true;
}

void SurfacePowerShellAndDimTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    auto num = [&](const char* u) { return SurfaceToolSession::parseNumeric(value, QString::fromLatin1(u), ok); };
    if (key == QLatin1String("toolMode")) m_toolModeIdx = SurfaceToolSession::parseChoiceIndex(value, {QStringLiteral("PowerShell"), QStringLiteral("Dimensions")});
    else if (key == QLatin1String("thicknessMm")) { const double v = num("mm"); if (ok) m_thicknessMm = v; }
    else if (key == QLatin1String("inward")) m_inward = SurfaceToolSession::parseBool(value, m_inward);
    else if (key == QLatin1String("rimProfile")) m_rimProfileIdx = SurfaceToolSession::parseChoiceIndex(value, {QStringLiteral("SoftBevel"), QStringLiteral("Rounded"), QStringLiteral("Flat")});
    else if (key == QLatin1String("moldClearanceOffsetMm")) { const double v = num("mm"); if (ok) m_moldOffsetMm = std::clamp(v, -5.0, 5.0); }
    else if (key == QLatin1String("useVariableThickness")) m_useVariableThickness = SurfaceToolSession::parseBool(value, m_useVariableThickness);
    else if (key == QLatin1String("secondaryRegionId")) { const double v = num(""); if (ok) m_secondaryRegionId = static_cast<int>(std::llround(v)); }
    else if (key == QLatin1String("secondaryThicknessMm")) { const double v = num("mm"); if (ok) m_secondaryThicknessMm = v; }
    else if (key == QLatin1String("pierceSelectedFaces")) m_pierceSelectedFaces = SurfaceToolSession::parseBool(value, m_pierceSelectedFaces);
    else if (key == QLatin1String("enableLocalPinchRelief")) m_enableLocalPinchRelief = SurfaceToolSession::parseBool(value, m_enableLocalPinchRelief);
    else if (key == QLatin1String("maxTransitionSlopeMmPerEdge")) { const double v = num("mm"); if (ok) m_maxTransitionSlopeMm = v; }
    else if (key == QLatin1String("removePowerShell")) m_removePowerShell = SurfaceToolSession::parseBool(value, false);
    else if (key == QLatin1String("respectPinned")) m_respectPinned = SurfaceToolSession::parseBool(value, m_respectPinned);
    else if (key == QLatin1String("respectSymmetry")) m_respectSymmetry = SurfaceToolSession::parseBool(value, m_respectSymmetry);
    else if (key == QLatin1String("maxIterations")) { const double v = num(""); if (ok) m_dimMaxIterations = std::clamp(static_cast<int>(std::llround(v)), 1, 60); }
}

ValidationSummary SurfacePowerShellAndDimTool::validate() const
{
    if (!m_session || m_session->activeCage.empty()) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_CAGE"), QStringLiteral("No active Sub-D cage."));
    }
    if (m_toolModeIdx == 0 && !m_removePowerShell && (!std::isfinite(m_thicknessMm) || m_thicknessMm < 0.20)) {
        return ValidationSummary::error(QStringLiteral("ERR_INVALID_THICKNESS"), QStringLiteral("Wall thickness must be >= 0.20 mm."));
    }
    if (m_toolModeIdx == 1) {
        const auto& cs = m_hasExplicitConstraints ? m_explicitConstraints : m_session->wave2Ext.dimensionConstraints;
        if (cs.empty()) {
            return ValidationSummary::error(QStringLiteral("ERR_SUBD_DIM_INVALID"), QStringLiteral("Add at least one dimension constraint first."));
        }
    }
    return ValidationSummary::ok();
}

bool SurfacePowerShellAndDimTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfacePowerShellAndDimTool::commit()
{
    const auto v = validate();
    if (!v.valid || !m_session) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_lastDiagCode = v.diagnostics.empty() ? QStringLiteral("ERR_INVALID_PARAMS") : v.diagnostics.front().code;
        m_metricText = v.diagnostics.empty() ? m_lastDiagCode : QStringLiteral("%1: %2").arg(m_lastDiagCode, v.diagnostics.front().message);
        return nullptr;
    }

    const SubDCore::SubDCage before = m_session->activeCage;
    if (m_toolModeIdx == 0) {
        if (m_removePowerShell) {
            m_session->pushLocalUndoSnapshot();
            m_session->wave2Ext.powerShellEnabled = false;
            m_session->wave2Ext.powerShellOptions.reset();
            m_session->thickenEnabled = false;
            m_session->lastPowerShellResult = SubDCore::PowerShellResult{};
            m_session->lastThickenResult = SubDCore::ThickenResult{};
            m_lastDiagCode.clear(); m_metricSeverity = DiagnosticSeverity::Info;
            m_metricText = QStringLiteral("Power Shell 5.0 removed.");
            return m_session->makeLocalCageUndoCommand(QStringLiteral("Remove Power Shell"), before, m_session->activeCage);
        }
        SubDCore::PowerShellOptions ps;
        ps.baseOptions.thicknessMm = m_thicknessMm;
        ps.baseOptions.inward = m_inward;
        ps.baseOptions.rimProfile = static_cast<SubDCore::RimProfile>(std::clamp(m_rimProfileIdx, 0, 2));
        ps.baseOptions.moldClearanceOffsetMm = m_moldOffsetMm;
        ps.baseOptions.enableTukeyFilter = true;
        ps.baseOptions.enableSelfIntersectionGuard = true;
        ps.baseOptions.clampWarnRatio = 0.70;
        ps.openFaceIndices = !m_openFaceIndices.empty()
            ? m_openFaceIndices
            : (m_pierceSelectedFaces ? m_session->selectedFaces : std::vector<int>{});
        ps.regionThicknessMm = m_regionThicknessMm;
        if (m_useVariableThickness && ps.regionThicknessMm.empty()) {
            ps.regionThicknessMm[0] = m_thicknessMm;
            ps.regionThicknessMm[m_secondaryRegionId] = m_secondaryThicknessMm;
            const size_t nF = m_session->activeCage.faceCount();
            bool hasTagged = false;
            for (size_t fi = 0; fi < nF && !hasTagged; ++fi) {
                hasTagged = (SubDCore::SubDCage::unpackUserRegion(m_session->activeCage.faceBoundaryGroup(static_cast<int>(fi))) == m_secondaryRegionId);
            }
            if (!hasTagged && nF >= 2ULL && ps.faceThicknessMm.empty()) {
                const std::set<int> openSet(ps.openFaceIndices.begin(), ps.openFaceIndices.end());
                if (!m_pierceSelectedFaces) {
                    for (int fi : m_session->selectedFaces) { if (fi >= 0 && static_cast<size_t>(fi) < nF && !openSet.count(fi)) ps.faceThicknessMm[fi] = m_secondaryThicknessMm; }
                }
                if (ps.faceThicknessMm.empty()) {
                    for (size_t fi = nF / 2ULL; fi < nF; ++fi) { if (!openSet.count(static_cast<int>(fi))) ps.faceThicknessMm[static_cast<int>(fi)] = m_secondaryThicknessMm; }
                }
            }
        }
        ps.maxTransitionSlopeMmPerEdge = m_maxTransitionSlopeMm;
        ps.enableLocalPinchRelief = m_enableLocalPinchRelief;

        const auto res = SubDCore::SubDPowerShellOps::shell(m_session->activeCage, ps);
        m_session->lastPowerShellResult = res;
        m_session->lastThickenResult = res.thicken;
        if (!res.thicken.ok) {
            m_metricSeverity = DiagnosticSeverity::Error;
            m_lastDiagCode = QString::fromStdString(res.thicken.diagnosticCode);
            m_metricText = QStringLiteral("%1: %2").arg(m_lastDiagCode, QString::fromStdString(res.thicken.errorMessage));
            return nullptr;
        }
        m_session->pushLocalUndoSnapshot();
        m_session->thickenEnabled = true;
        m_session->thickenOptions = ps.baseOptions;
        m_session->keepOpenShell = false;
        m_session->wave2Ext.powerShellOptions = ps;
        m_session->wave2Ext.powerShellEnabled = true;
        m_lastDiagCode = QString::fromStdString(res.thicken.diagnosticCode);
        m_metricSeverity = res.thicken.warnClamped ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
        m_metricText = QStringLiteral("Power Shell 5.0 OK: t=%1 mm \u00B7 pierced=%2f \u00B7 relief=%3v \u00B7 OuterDrift=%4 mm")
            .arg(m_thicknessMm, 0, 'f', 2).arg(res.piercedFaceCount)
            .arg(res.relievedVertexCount).arg(res.maxOuterSkinDriftMm, 0, 'f', 3);
        return m_session->makeLocalCageUndoCommand(QStringLiteral("Power Shell 5.0"), before, m_session->activeCage);
    }

    const auto& cs = m_hasExplicitConstraints ? m_explicitConstraints : m_session->wave2Ext.dimensionConstraints;
    SubDCore::SubDDimensionSolveOptions dOpts;
    dOpts.maxIterations = m_dimMaxIterations;
    dOpts.respectPinned = m_respectPinned;
    if (m_respectSymmetry && m_session->liveSymmetryActive && m_session->symmetrySpec.has_value()) {
        dOpts.useSymmetryPlane = true;
        dOpts.symmetryPlane = *m_session->symmetrySpec;
    }
    const auto res = SubDCore::SubDDimensionSolver::solve(m_session->activeCage, cs, dOpts);
    m_session->lastDimensionResult = res;
    if (!res.ok) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_lastDiagCode = QString::fromStdString(res.diagnosticCode);
        QStringList ids;
        for (int cid : res.conflictingConstraintIds) ids.push_back(QStringLiteral("#%1").arg(cid));
        m_metricText = QStringLiteral("%1 (%2): %3").arg(m_lastDiagCode, ids.join(QStringLiteral(", ")), QString::fromStdString(res.errorMessage));
        return nullptr;
    }

    m_session->pushLocalUndoSnapshot();
    m_session->activeCage = res.solvedCage;
    m_session->wave2Ext.dimensionConstraints = cs;
    m_session->wave2Ext.dimensionSolveOptions = dOpts;
    m_session->wave2Ext.dimensionsEnabled = true;
    m_session->checkCageSelfIntersection();
    m_session->notifyPositionsChanged();
    m_lastDiagCode.clear();
    m_metricSeverity = DiagnosticSeverity::Info;
    m_metricText = QStringLiteral("Sub-D Dimensions solved (%1): dist %2 mm \u00B7 angle %3 deg")
        .arg(cs.size()).arg(res.maxDistResidualMm, 0, 'f', 4).arg(res.maxAngleResidualDeg, 0, 'f', 3);
    return m_session->makeLocalCageUndoCommand(QStringLiteral("Solve Sub-D Dimensions"), before, m_session->activeCage);
}

void SurfacePowerShellAndDimTool::onCancel() {}

} // namespace TubeCAD::App
