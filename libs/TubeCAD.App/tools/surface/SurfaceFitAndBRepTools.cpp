// libs/TubeCAD.App/tools/surface/SurfaceFitAndBRepTools.cpp
// Layer 4 headless implementations for Keep-Out/WheelArch Q4, Shrink Wrap L0/L1, and Diagnostic Thicken (ZERO QtWidgets/VTK).
#include <surface/SurfaceFitAndBRepTools.h>

#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::App {
namespace {

bool tessellateShapeToTriMesh(const TopoDS_Shape& shape, SubDCore::CleanTriMesh& outMesh)
{
    outMesh.vertices.clear();
    outMesh.triangles.clear();
    if (shape.IsNull()) return false;
    BRepMesh_IncrementalMesh mesher(shape, 1.5, Standard_False, 0.4, Standard_True);
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
        TopLoc_Location loc;
        const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(TopoDS::Face(exp.Current()), loc);
        if (tri.IsNull() || tri->NbTriangles() == 0) continue;
        const gp_Trsf trsf = loc.Transformation();
        const int base = static_cast<int>(outMesh.vertices.size());
        for (int i = 1; i <= tri->NbNodes(); ++i) {
            const gp_Pnt p = tri->Node(i).Transformed(trsf);
            outMesh.vertices.emplace_back(p.X(), p.Y(), p.Z());
        }
        for (int t = 1; t <= tri->NbTriangles(); ++t) {
            int n1 = 0, n2 = 0, n3 = 0;
            tri->Triangle(t).Get(n1, n2, n3);
            outMesh.triangles.push_back({base + n1 - 1, base + n2 - 1, base + n3 - 1});
        }
    }
    return !outMesh.triangles.empty();
}

CommandDescriptor makeToolDesc(const QString& id, const QString& label, const QString& group,
                               const QString& icon, const QString& shortcut, const QString& tooltip)
{
    CommandDescriptor d;
    d.id = id;
    d.label = label;
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = group;
    d.iconPath = icon;
    d.shortcut = shortcut;
    d.tooltip = tooltip;
    return d;
}

QString firstDiagText(const ValidationSummary& v)
{
    if (v.diagnostics.empty()) return QString();
    const auto& d = v.diagnostics.front();
    return d.code.isEmpty() ? d.message : QStringLiteral("%1: %2").arg(d.code, d.message);
}

} // namespace

// ============================================================================
// SurfaceKeepOutTool (INS-SF-03/F01 — Keep-Out Guard + 4 Wheel Arch Q4 + Push-Out)
// ============================================================================

SurfaceKeepOutTool::SurfaceKeepOutTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceKeepOutTool::descriptor() const
{
    return makeToolDesc(QStringLiteral("surf.keep_out"), QStringLiteral("Keep-Out Guard"),
                        QStringLiteral("Shape & Guide"), QStringLiteral("sf_keep_out"), QStringLiteral("K"),
                        QStringLiteral("Keep-Out clearance [K], 4 Wheel Arch Envelopes (Q4) & Auto Push-Out"));
}

PropertySchema SurfaceKeepOutTool::propertySchema() const
{
    PropertySchema s;
    s.addField(NumericExprField{QStringLiteral("minClearanceMm"), QStringLiteral("Min Clearance"), QStringLiteral("mm"), 0.5, 100.0, 1.0, m_minClearanceMm});
    s.addField(CheckboxField{QStringLiteral("includeThickness"), QStringLiteral("Include Wall Thickness"), m_includeThickness});
    s.addField(CheckboxField{QStringLiteral("enableWheelArches"), QStringLiteral("4 Wheel Arch Envelopes (Q4)"), m_enableWheelArches});
    s.addField(NumericExprField{QStringLiteral("tireOdMm"), QStringLiteral("Tire OD"), QStringLiteral("mm"), 200.0, 1400.0, 10.0, m_wheelParams.tireOdMm});
    s.addField(NumericExprField{QStringLiteral("tireWidthMm"), QStringLiteral("Tire Width W"), QStringLiteral("mm"), 60.0, 500.0, 5.0, m_wheelParams.tireWidthMm});
    s.addField(NumericExprField{QStringLiteral("bumpMm"), QStringLiteral("Bump Travel"), QStringLiteral("mm"), 0.0, 350.0, 5.0, m_wheelParams.bumpMm});
    s.addField(NumericExprField{QStringLiteral("reboundMm"), QStringLiteral("Rebound Travel"), QStringLiteral("mm"), 0.0, 350.0, 5.0, m_wheelParams.reboundMm});
    s.addField(NumericExprField{QStringLiteral("frontSteerDeg"), QStringLiteral("Front Steer"), QStringLiteral("deg"), 0.0, 55.0, 1.0, m_wheelParams.frontSteerDeg});
    s.addField(NumericExprField{QStringLiteral("rearSteerDeg"), QStringLiteral("Rear Steer"), QStringLiteral("deg"), 0.0, 55.0, 1.0, m_wheelParams.rearSteerDeg});
    s.addField(CheckboxField{QStringLiteral("runAutoPushOut"), QStringLiteral("Auto Push-Out"), m_runAutoPushOut});
    return s;
}

void SurfaceKeepOutTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_session) {
        m_minClearanceMm = m_session->keepOutOptions.minClearanceMm;
        m_includeThickness = m_session->keepOutOptions.includeThickness;
        m_enableWheelArches = m_session->wheelArchEnabled;
        m_wheelParams = m_session->wheelArchParams;
    }
    m_metricText = QStringLiteral("Keep-Out Guard ready (c_min = %1 mm)").arg(m_minClearanceMm, 0, 'f', 1);
}

void SurfaceKeepOutTool::onEntityPicked(const PickHit& hit)
{
    if (!m_session) return;
    const QString key = !hit.label.isEmpty() ? hit.label : QStringLiteral("entity_%1").arg(hit.entityId);
    m_session->keepOutEntityIds.insert(key);
    m_metricText = QStringLiteral("Keep-Out obstacles: %1").arg(m_session->keepOutEntityIds.size());
}

void SurfaceKeepOutTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    auto num = [&](const char* u) { return SurfaceToolSession::parseNumeric(value, QString::fromLatin1(u), ok); };
    if (key == QLatin1String("minClearanceMm")) { const double v = num("mm"); if (ok) m_minClearanceMm = v; }
    else if (key == QLatin1String("includeThickness")) m_includeThickness = SurfaceToolSession::parseBool(value, m_includeThickness);
    else if (key == QLatin1String("enableWheelArches")) m_enableWheelArches = SurfaceToolSession::parseBool(value, m_enableWheelArches);
    else if (key == QLatin1String("tireOdMm")) { const double v = num("mm"); if (ok) m_wheelParams.tireOdMm = v; }
    else if (key == QLatin1String("tireWidthMm")) { const double v = num("mm"); if (ok) m_wheelParams.tireWidthMm = v; }
    else if (key == QLatin1String("bumpMm")) { const double v = num("mm"); if (ok) m_wheelParams.bumpMm = v; }
    else if (key == QLatin1String("reboundMm")) { const double v = num("mm"); if (ok) m_wheelParams.reboundMm = v; }
    else if (key == QLatin1String("frontSteerDeg")) { const double v = num("deg"); if (ok) m_wheelParams.frontSteerDeg = v; }
    else if (key == QLatin1String("rearSteerDeg")) { const double v = num("deg"); if (ok) m_wheelParams.rearSteerDeg = v; }
    else if (key == QLatin1String("runAutoPushOut")) m_runAutoPushOut = SurfaceToolSession::parseBool(value, m_runAutoPushOut);
}

ValidationSummary SurfaceKeepOutTool::validate() const
{
    if (!m_session) return ValidationSummary::error(QStringLiteral("ERR_NO_SESSION"), QStringLiteral("No Surface session."));
    if (!std::isfinite(m_minClearanceMm) || m_minClearanceMm <= 0.0) {
        return ValidationSummary::error(QStringLiteral("ERR_INVALID_CLEARANCE"), QStringLiteral("Min clearance must be positive."));
    }
    if (m_enableWheelArches) {
        if (!std::isfinite(m_wheelParams.tireOdMm) || m_wheelParams.tireOdMm <= 0.0 ||
            !std::isfinite(m_wheelParams.tireWidthMm) || m_wheelParams.tireWidthMm <= 0.0 ||
            !std::isfinite(m_wheelParams.bumpMm) || m_wheelParams.bumpMm < 0.0 ||
            !std::isfinite(m_wheelParams.reboundMm) || m_wheelParams.reboundMm < 0.0 ||
            std::abs(m_wheelParams.frontSteerDeg) > 55.0 || std::abs(m_wheelParams.rearSteerDeg) > 55.0) {
            return ValidationSummary::error(
                QStringLiteral("ERR_INVALID_WHEEL_ARCH_PARAMS"),
                QStringLiteral("OD>0, W>0, Bump/Rebound>=0, |Steer|<=55 deg required."));
        }
    }
    return ValidationSummary::ok();
}

bool SurfaceKeepOutTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceKeepOutTool::commit()
{
    const auto v = validate();
    if (!v.valid || !m_session) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_metricText = firstDiagText(v);
        return nullptr;
    }

    const SubDCore::SubDCage before = m_session->activeCage;
    std::vector<SubDCore::WheelArchEnvelope> envelopes;
    if (m_enableWheelArches) {
        const auto buildRes = SubDCore::WheelArchEnvelopeBuilder::buildFourWheelEnvelopes(m_wheelParams);
        if (!buildRes.ok) {
            m_metricSeverity = DiagnosticSeverity::Error;
            m_metricText = QString::fromStdString(buildRes.diagnosticCode + ": " + buildRes.errorMessage);
            return nullptr;
        }
        envelopes = buildRes.envelopes;
        m_session->wheelArchEnabled = true;
        m_session->wheelArchParams = m_wheelParams;
        m_session->wheelArchEnvelopes = envelopes;
    } else {
        m_session->wheelArchEnabled = false;
        m_session->wheelArchEnvelopes.clear();
    }

    std::vector<SubDCore::KeepOutSourceMesh> sources;
    bool scanRequested = false;
    if (m_session->partDocument && !m_session->keepOutEntityIds.isEmpty()) {
        for (const auto& body : m_session->partDocument->bodyRegistry().activeBodies()) {
            const QString bid = QStringLiteral("body_%1").arg(body.bodyId);
            if (!m_session->keepOutEntityIds.contains(bid) && !m_session->keepOutEntityIds.contains(body.name)) continue;
            SubDCore::KeepOutSourceMesh bSrc;
            bSrc.name = body.name.toStdString();
            bSrc.isClosedObstacle = (body.kind == Model::BodyKind::Solid);
            if (tessellateShapeToTriMesh(body.shape, bSrc.triMesh)) sources.push_back(std::move(bSrc));
        }
    }
    for (const QString& eid : m_session->keepOutEntityIds) {
        if (!eid.startsWith(QLatin1String("body_"))) { scanRequested = true; break; }
    }
    if (scanRequested && m_session->scanState && m_session->scanState->rawMesh) {
        SubDCore::KeepOutSourceMesh src;
        src.name = "ScanKeepOut";
        src.rawMesh = m_session->scanState->rawMesh;
        src.isClosedObstacle = false;
        sources.push_back(std::move(src));
    }

    m_session->keepOutOptions.minClearanceMm = m_minClearanceMm;
    m_session->keepOutOptions.includeThickness = m_includeThickness;
    m_session->keepOutOptions.inwardThicknessMm = m_session->thickenEnabled ? m_session->thickenOptions.thicknessMm : 2.5;

    if (!sources.empty() || !envelopes.empty()) {
        std::string bvhErr;
        if (m_session->keepOutEngine.buildUnifiedBvh(sources, envelopes, &bvhErr) && !m_session->activeCage.empty()) {
            m_session->lastKeepOutResult = m_session->keepOutEngine.queryClearance(
                m_session->activeCage, m_session->keepOutOptions);
            if (m_runAutoPushOut && m_session->lastKeepOutResult.warnKeepOutClearance) {
                SubDCore::AutoPushOutOptions po;
                po.minClearanceMm = m_minClearanceMm;
                po.includeThickness = m_includeThickness;
                po.inwardThicknessMm = m_session->keepOutOptions.inwardThicknessMm;
                po.respectPinnedVertices = true;
                const auto pushRes = m_session->keepOutEngine.autoPushOut(m_session->activeCage, po);
                if (pushRes.ok) {
                    m_session->pushLocalUndoSnapshot();
                    m_session->activeCage = pushRes.pushedCage;
                    m_session->lastKeepOutResult = m_session->keepOutEngine.queryClearance(
                        m_session->activeCage, m_session->keepOutOptions);
                    m_session->notifyPositionsChanged();
                    m_metricSeverity = pushRes.warnPushOutPinched ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
                    m_metricText = pushRes.warnPushOutPinched
                        ? QStringLiteral("WARN_PUSHOUT_PINCHED: MinClr %1 mm (%2 pinched verts)")
                              .arg(pushRes.minClearanceAfterMm, 0, 'f', 2).arg(pushRes.pinchedVertices.size())
                        : QStringLiteral("Auto Push-Out OK: MinClr %1 -> %2 mm (0 folds)")
                              .arg(pushRes.minClearanceBeforeMm, 0, 'f', 2).arg(pushRes.minClearanceAfterMm, 0, 'f', 2);
                    return m_session->makeLocalCageUndoCommand(QStringLiteral("Auto Push-Out"), before, m_session->activeCage);
                }
            }
            m_metricSeverity = m_session->lastKeepOutResult.warnKeepOutClearance
                ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
            m_metricText = m_session->lastKeepOutResult.warnKeepOutClearance
                ? QStringLiteral("WARN_KEEPOUT_CLEARANCE: MinClr %1 mm (%2 verts)")
                      .arg(m_session->lastKeepOutResult.minEffectiveClearanceMm, 0, 'f', 1)
                      .arg(m_session->lastKeepOutResult.violatingVertices.size())
                : QStringLiteral("Keep-Out Clear: MinClr +%1 mm (%2 Wheel Arches)")
                      .arg(m_session->lastKeepOutResult.minEffectiveClearanceMm, 0, 'f', 1)
                      .arg(envelopes.size());
        }
    } else {
        m_metricSeverity = DiagnosticSeverity::Info;
        m_metricText = QStringLiteral("Keep-Out Guard updated (0 obstacles selected).");
    }

    return m_session->makeLocalCageUndoCommand(QStringLiteral("Keep-Out Guard"), before, m_session->activeCage);
}

void SurfaceKeepOutTool::onCancel() {}

// ============================================================================
// SurfaceShrinkWrapTool (INS-SF-03/F02 — L0/L1, Smooth<->Fit, Clear to L0)
// ============================================================================

SurfaceShrinkWrapTool::SurfaceShrinkWrapTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceShrinkWrapTool::descriptor() const
{
    return makeToolDesc(QStringLiteral("surf.shrink_wrap"), QStringLiteral("Shrink Wrap"),
                        QStringLiteral("Fit & Thicken"), QStringLiteral("sf_shrink_wrap"), QString(),
                        QStringLiteral("Inverse limit-surface Shrink Wrap (L0/L1, Smooth<->Fit, Pin/Free-Pull)"));
}

PropertySchema SurfaceShrinkWrapTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("level"), QStringLiteral("Detail Level"),
                                    {QStringLiteral("L0 Interactive (~0.4s)"), QStringLiteral("L1 Detail Bake (~2.5s)")}, m_levelIdx});
    s.addField(SliderField{QStringLiteral("smoothFitRatio"), QStringLiteral("Smooth <-> Fit"), 0.0, 1.0, m_smoothFitRatio});
    s.addField(NumericExprField{QStringLiteral("maxSearchDistMm"), QStringLiteral("Max Search Dist"), QStringLiteral("mm"), 2.0, 100.0, 1.0, m_maxSearchDistMm});
    s.addField(CheckboxField{QStringLiteral("respectPinFreePull"), QStringLiteral("Respect Pin / Free-Pull"), m_respectPinFreePull});
    s.addField(CheckboxField{QStringLiteral("excludeHoles"), QStringLiteral("Exclude Kept Scan Holes"), m_excludeHoles});
    s.addField(CheckboxField{QStringLiteral("respectSymmetry"), QStringLiteral("Respect Live Symmetry G1"), m_respectSymmetry});
    s.addField(CheckboxField{QStringLiteral("clearToL0"), QStringLiteral("Clear Shrink Wrap to L0"), m_clearToL0});
    return s;
}

void SurfaceShrinkWrapTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_clearToL0 = false;
    if (m_session) {
        m_levelIdx = m_session->shrinkWrapOptions.bakeLevel1Offset ? 1 : 0;
        m_smoothFitRatio = (m_session->shrinkWrapOptions.smoothFitRatio >= 0.0)
            ? m_session->shrinkWrapOptions.smoothFitRatio : 0.50;
        m_maxSearchDistMm = m_session->shrinkWrapOptions.maxSearchDistMm;
        m_respectPinFreePull = m_session->shrinkWrapOptions.respectPinFreePull;
    }
    m_metricText = QStringLiteral("Shrink Wrap ready (Smooth<->Fit = %1)").arg(m_smoothFitRatio, 0, 'f', 2);
}

void SurfaceShrinkWrapTool::onEntityPicked(const PickHit&) {}

void SurfaceShrinkWrapTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("level")) {
        m_levelIdx = SurfaceToolSession::parseChoiceIndex(value, {QStringLiteral("L0"), QStringLiteral("L1")});
    } else if (key == QLatin1String("smoothFitRatio")) {
        const double v = SurfaceToolSession::parseNumeric(value, QString(), ok);
        if (ok) m_smoothFitRatio = std::clamp(v, 0.0, 1.0);
    } else if (key == QLatin1String("maxSearchDistMm")) {
        const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        if (ok) m_maxSearchDistMm = std::clamp(v, 2.0, 100.0);
    } else if (key == QLatin1String("respectPinFreePull")) {
        m_respectPinFreePull = SurfaceToolSession::parseBool(value, m_respectPinFreePull);
    } else if (key == QLatin1String("excludeHoles")) {
        m_excludeHoles = SurfaceToolSession::parseBool(value, m_excludeHoles);
    } else if (key == QLatin1String("respectSymmetry")) {
        m_respectSymmetry = SurfaceToolSession::parseBool(value, m_respectSymmetry);
    } else if (key == QLatin1String("clearToL0")) {
        m_clearToL0 = SurfaceToolSession::parseBool(value, false);
    }
}

ValidationSummary SurfaceShrinkWrapTool::validate() const
{
    if (!m_session || m_session->activeCage.empty()) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_CAGE"), QStringLiteral("No active Sub-D cage to Shrink Wrap."));
    }
    if (m_clearToL0) {
        if (!m_session->preShrinkWrapL0Cage.has_value()) {
            return ValidationSummary::error(QStringLiteral("ERR_NO_L0_SNAPSHOT"), QStringLiteral("No pre-ShrinkWrap L0 cage stored."));
        }
        return ValidationSummary::ok();
    }
    if (!m_session->scanState || !m_session->scanState->bvh) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_SCAN_MESH"), QStringLiteral("Load a Reference Scan STL before running Shrink Wrap."));
    }
    return ValidationSummary::ok();
}

bool SurfaceShrinkWrapTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceShrinkWrapTool::commit()
{
    const auto v = validate();
    if (!v.valid || !m_session) {
        m_metricSeverity = DiagnosticSeverity::Warning;
        m_metricText = firstDiagText(v);
        return nullptr;
    }

    const SubDCore::SubDCage before = m_session->activeCage;
    if (m_clearToL0 && m_session->preShrinkWrapL0Cage.has_value()) {
        m_session->pushLocalUndoSnapshot();
        m_session->activeCage = *m_session->preShrinkWrapL0Cage;
        m_session->wave2Ext.multiResLod.reset();
        m_session->lastLodResult = SubDCore::MultiResLodResult{};
        m_session->notifyTopologyChanged();
        m_metricSeverity = DiagnosticSeverity::Info;
        m_metricText = QStringLiteral("Cleared Shrink Wrap back to L0 cage (%1 quads).")
            .arg(m_session->activeCage.faceCount());
        return m_session->makeLocalCageUndoCommand(QStringLiteral("Clear Shrink Wrap to L0"), before, m_session->activeCage);
    }

    if (!m_session->preShrinkWrapL0Cage.has_value()) {
        m_session->preShrinkWrapL0Cage = m_session->activeCage;
    }

    SubDCore::ShrinkWrapOptions opts;
    opts.bakeLevel1Offset = (m_levelIdx == 1);
    opts.smoothFitRatio = m_smoothFitRatio;
    opts.maxSearchDistMm = m_maxSearchDistMm;
    opts.respectPinFreePull = m_respectPinFreePull;
    opts.holeRimExcludeRadiusMm = m_excludeHoles ? 1.5 : 0.0;
    if (m_excludeHoles && m_session->scanState && m_session->scanState->rawMesh) {
        opts.interiorHoleRimPoints = SubDCore::ShrinkWrapSolver::detectInteriorHoleRimPoints(*m_session->scanState->rawMesh);
    }
    if (m_respectSymmetry && m_session->liveSymmetryActive && m_session->symmetrySpec.has_value()) {
        opts.useSymmetryPlane = true;
        opts.symmetryPlane = *m_session->symmetrySpec;
    }
    m_session->shrinkWrapOptions = opts;

    const auto res = SubDCore::ShrinkWrapSolver::solve(m_session->activeCage, m_session->scanState->bvh, opts);
    m_session->lastShrinkWrapResult = res;
    if (!res.ok) {
        m_metricSeverity = DiagnosticSeverity::Warning;
        m_metricText = QString::fromStdString(res.errorMessage.empty()
                                                  ? std::string("No scan samples within search radius.")
                                                  : res.errorMessage);
        return nullptr;
    }

    m_session->pushLocalUndoSnapshot();
    const bool topoChanged = (res.fittedCage.vertexCount() != before.vertexCount() || res.fittedCage.faceCount() != before.faceCount());
    m_session->activeCage = res.fittedCage;
    if (topoChanged) {
        const auto savedL0 = m_session->preShrinkWrapL0Cage;
        m_session->clearTopologyBoundWave2State(false);
        m_session->preShrinkWrapL0Cage = savedL0;
    } else {
        m_session->wave2Ext.multiResLod.reset();
        m_session->lastLodResult = SubDCore::MultiResLodResult{};
    }
    m_session->checkCageSelfIntersection();
    m_session->notifyTopologyChanged();
    m_metricSeverity = (res.deviationMap.rmsMm <= 0.15) ? DiagnosticSeverity::Info : DiagnosticSeverity::Warning;
    m_metricText = QStringLiteral("Shrink Wrap %1: RMS %2 mm · P95 %3 mm · Max %4 mm")
        .arg(opts.bakeLevel1Offset ? QStringLiteral("L1") : QStringLiteral("L0"))
        .arg(res.deviationMap.rmsMm, 0, 'f', 3)
        .arg(res.deviationMap.p95Mm, 0, 'f', 3)
        .arg(res.deviationMap.maxMm, 0, 'f', 2);
    return m_session->makeLocalCageUndoCommand(QStringLiteral("Shrink Wrap"), before, m_session->activeCage);
}

void SurfaceShrinkWrapTool::onCancel() {}

// ============================================================================
// SurfaceDiagnosticThickenTool (INS-SF-04/F01 — Red Clamped + Soft Bevel + Mold Offset)
// ============================================================================

SurfaceDiagnosticThickenTool::SurfaceDiagnosticThickenTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceDiagnosticThickenTool::descriptor() const
{
    return makeToolDesc(QStringLiteral("surf.thicken"), QStringLiteral("Thicken Shell"),
                        QStringLiteral("Fit & Thicken"), QStringLiteral("sf_thicken"), QString(),
                        QStringLiteral("Diagnostic Sub-D Thicken with Red Clamped preview, Soft Bevel & Mold Offset"));
}

PropertySchema SurfaceDiagnosticThickenTool::propertySchema() const
{
    PropertySchema s;
    s.addField(NumericExprField{QStringLiteral("thicknessMm"), QStringLiteral("Wall Thickness (t)"), QStringLiteral("mm"), 0.40, 25.0, 0.25, m_thicknessMm});
    s.addField(CheckboxField{QStringLiteral("inward"), QStringLiteral("Inward (Keep A-Skin)"), m_inward});
    s.addField(SegmentedToggleField{QStringLiteral("rimProfile"), QStringLiteral("Rim Profile"),
                                    {QStringLiteral("Soft Bevel (2.5)"), QStringLiteral("Rounded"), QStringLiteral("Flat")}, m_rimProfileIdx});
    s.addField(NumericExprField{QStringLiteral("moldClearanceOffsetMm"), QStringLiteral("Mold Clearance Offset"), QStringLiteral("mm"), -5.0, 5.0, 0.10, m_moldOffsetMm});
    s.addField(CheckboxField{QStringLiteral("removeThicken"), QStringLiteral("Remove Thicken"), m_removeThicken});
    return s;
}

void SurfaceDiagnosticThickenTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_removeThicken = false;
    if (m_session) {
        m_thicknessMm = m_session->thickenOptions.thicknessMm;
        m_inward = m_session->thickenOptions.inward;
        m_rimProfileIdx = static_cast<int>(m_session->thickenOptions.rimProfile);
        m_moldOffsetMm = m_session->thickenOptions.moldClearanceOffsetMm;
    }
    m_metricText = QStringLiteral("Diagnostic Thicken t = %1 mm (Soft Bevel 2.5)").arg(m_thicknessMm, 0, 'f', 2);
}

void SurfaceDiagnosticThickenTool::onEntityPicked(const PickHit&) {}

void SurfaceDiagnosticThickenTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("thicknessMm")) {
        const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        if (ok) m_thicknessMm = v;
    } else if (key == QLatin1String("inward")) {
        m_inward = SurfaceToolSession::parseBool(value, m_inward);
    } else if (key == QLatin1String("rimProfile")) {
        m_rimProfileIdx = SurfaceToolSession::parseChoiceIndex(
            value, {QStringLiteral("Soft Bevel (2.5)"), QStringLiteral("Rounded"), QStringLiteral("Flat")});
    } else if (key == QLatin1String("moldClearanceOffsetMm")) {
        const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        if (ok) m_moldOffsetMm = std::clamp(v, -5.0, 5.0);
    } else if (key == QLatin1String("removeThicken")) {
        m_removeThicken = SurfaceToolSession::parseBool(value, false);
    }
}

ValidationSummary SurfaceDiagnosticThickenTool::validate() const
{
    if (!m_session || m_session->activeCage.empty()) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_CAGE"), QStringLiteral("No active Sub-D cage to Thicken."));
    }
    if (!m_removeThicken && (!std::isfinite(m_thicknessMm) || m_thicknessMm < 0.20)) {
        return ValidationSummary::error(QStringLiteral("ERR_INVALID_THICKNESS"), QStringLiteral("Wall thickness must be >= 0.20 mm."));
    }
    return ValidationSummary::ok();
}

bool SurfaceDiagnosticThickenTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceDiagnosticThickenTool::commit()
{
    const auto v = validate();
    if (!v.valid || !m_session) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_metricText = firstDiagText(v);
        return nullptr;
    }

    auto clearPowerShell = [&]() {
        m_session->wave2Ext.powerShellEnabled = false;
        m_session->wave2Ext.powerShellOptions.reset();
        m_session->lastPowerShellResult = SubDCore::PowerShellResult{};
    };
    const SubDCore::SubDCage before = m_session->activeCage;
    if (m_removeThicken) {
        m_session->thickenEnabled = false;
        m_session->lastThickenResult = SubDCore::ThickenResult{};
        clearPowerShell();
        m_metricSeverity = DiagnosticSeverity::Info;
        m_metricText = QStringLiteral("Thicken / Power Shell removed — open Sub-D sheet restored.");
        return m_session->makeLocalCageUndoCommand(QStringLiteral("Remove Thicken"), before, m_session->activeCage);
    }

    SubDCore::ThickenOptions opts;
    opts.thicknessMm = m_thicknessMm; opts.inward = m_inward;
    opts.rimProfile = static_cast<SubDCore::RimProfile>(std::clamp(m_rimProfileIdx, 0, 2));
    opts.moldClearanceOffsetMm = m_moldOffsetMm; opts.rimCreaseSharpness = -1.0;
    opts.enableTukeyFilter = true; opts.enableSelfIntersectionGuard = true; opts.clampWarnRatio = 0.70;

    const auto res = SubDCore::SubDCageThickener::thicken(m_session->activeCage, opts);
    m_session->lastThickenResult = res;
    if (!res.ok) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_metricText = QString::fromStdString(res.errorMessage);
        return nullptr;
    }

    m_session->thickenEnabled = true; m_session->thickenOptions = opts; m_session->keepOpenShell = false;
    clearPowerShell();
    m_metricSeverity = res.warnClamped ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
    m_metricText = res.warnClamped
        ? QStringLiteral("WARN_THICKEN_CLAMPED: %1 verts < 70% t (Min T = %2 mm)")
              .arg(res.clampedVertexIndices.size()).arg(res.minMeasuredThicknessMm, 0, 'f', 2)
        : QStringLiteral("Thicken Safe: t=%1 mm · Min T=%2 mm · Mold %3 mm · 0 Clamped")
              .arg(m_thicknessMm, 0, 'f', 2)
              .arg(res.minMeasuredThicknessMm, 0, 'f', 2)
              .arg(m_moldOffsetMm, 0, 'f', 2);
    return m_session->makeLocalCageUndoCommand(QStringLiteral("Diagnostic Thicken"), before, m_session->activeCage);
}

void SurfaceDiagnosticThickenTool::onCancel() {}

} // namespace TubeCAD::App
