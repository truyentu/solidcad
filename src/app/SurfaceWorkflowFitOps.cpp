// src/app/SurfaceWorkflowFitOps.cpp
// Companion implementation for INS-SF-03 & INS-SF-04/F01 (Keep-Out + 4 Wheel Arches, Shrink Wrap L0/L1, Diagnostic Thicken)
#include "SurfaceWorkflowController.h"

#include "SurfaceSubDController.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/SubDCore/KeepOutClearanceEngine.h>
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h>
#include <surface/SurfaceFitAndBRepTools.h>
#include <surface/SurfaceToolSession.h>

#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

#include <QWidget>

namespace TubeCAD::AppShell {
namespace {

bool tessellateObstacleShape(const TopoDS_Shape& shape, SubDCore::CleanTriMesh& outMesh)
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

} // namespace

int SurfaceWorkflowController::countExtraordinaryVertices(const SubDCore::SubDCage& cage)
{
    const auto valences = cage.computeVertexValences();
    const auto boundary = cage.computeBoundaryVertexMask();
    int ev = 0;
    for (size_t i = 0; i < valences.size() && i < boundary.size(); ++i) {
        if (!boundary[i] && valences[i] != 4) ++ev;
    }
    return ev;
}

void SurfaceWorkflowController::refreshTopoStatsIfActive()
{
    if (!m_inspectionStrip || !m_inspectionStrip->isVisible() || !m_inspectionStrip->isTopoOverlayActive()) return;
    if (!m_subDCtrl || !m_subDCtrl->session()) return;
    const auto& sess = *m_subDCtrl->session();
    m_inspectionStrip->setTopoStats(
        countExtraordinaryVertices(sess.activeCage),
        static_cast<int>(sess.lastSelfIntersect.invalidFaceIndices.size()),
        static_cast<int>(sess.lastThickenResult.clampedVertexIndices.size()));
    handleViewportResized();
}

void SurfaceWorkflowController::hideViewportBreadcrumb()
{
    auto hideIn = [](QWidget* root) {
        if (!root) return;
        for (QWidget* w : root->findChildren<QWidget*>()) {
            if (w && w->isVisible() &&
                QLatin1String(w->metaObject()->className()).contains(QLatin1String("SelectionBreadcrumbBar"))) {
                w->hide();
            }
        }
    };
    hideIn(m_viewportHost);
    hideIn(m_vtkWidget);
}

void SurfaceWorkflowController::rebuildKeepOutObstacles()
{
    if (!m_subDCtrl || !m_subDCtrl->session()) return;
    auto& sess = *m_subDCtrl->session();
    std::vector<SubDCore::KeepOutSourceMesh> sources;
    if (m_partDoc && !sess.keepOutEntityIds.isEmpty()) {
        for (const auto& body : m_partDoc->bodyRegistry().activeBodies()) {
            const QString bid = QStringLiteral("body_%1").arg(body.bodyId);
            if (!sess.keepOutEntityIds.contains(bid) && !sess.keepOutEntityIds.contains(body.name)) continue;
            SubDCore::KeepOutSourceMesh bSrc;
            bSrc.name = body.name.toStdString();
            bSrc.isClosedObstacle = (body.kind == Model::BodyKind::Solid);
            if (tessellateObstacleShape(body.shape, bSrc.triMesh)) sources.push_back(std::move(bSrc));
        }
    }
    bool scanRequested = false;
    for (const QString& eid : sess.keepOutEntityIds) {
        if (!eid.startsWith(QLatin1String("body_"))) { scanRequested = true; break; }
    }
    if (scanRequested && sess.scanState && sess.scanState->hasRawMesh()) {
        SubDCore::KeepOutSourceMesh scanObs;
        scanObs.name = "SidebarKeepOut";
        scanObs.rawMesh = sess.scanState->rawMesh;
        scanObs.isClosedObstacle = false;
        sources.push_back(std::move(scanObs));
    }
    const auto& envs = sess.wheelArchEnabled ? sess.wheelArchEnvelopes : std::vector<SubDCore::WheelArchEnvelope>{};
    if (!sources.empty() || !envs.empty()) {
        sess.keepOutEngine.buildUnifiedBvh(sources, envs);
    }
}

void SurfaceWorkflowController::refreshKeepOutEvaluation(bool updateGlowOverlay)
{
    if (!m_subDCtrl || !m_subDCtrl->session()) return;
    auto& sess = *m_subDCtrl->session();
    if (sess.activeCage.empty() || !sess.keepOutEngine.isReady()) return;
    sess.lastKeepOutResult = sess.keepOutEngine.queryClearance(sess.activeCage, sess.keepOutOptions);
    if (updateGlowOverlay && m_analysisOverlay) {
        m_analysisOverlay->updateKeepOutGlow(sess.activeCage, sess.lastKeepOutResult, sess.keepOutOptions.minClearanceMm);
    }
    if (m_inspectionStrip) {
        m_inspectionStrip->setKeepOutStats(sess.lastKeepOutResult.minEffectiveClearanceMm,
                                           static_cast<int>(sess.lastKeepOutResult.violatingVertices.size()),
                                           sess.keepOutGlowActive);
        handleViewportResized();
    }
}

void SurfaceWorkflowController::openKeepOutCard()
{
    if (!m_subDCtrl) return;
    if (!m_subDCtrl->isInSubDEditMode()) m_subDCtrl->enterSubDEditMode(-1);
    hideAllWorkflowCards();
    hideViewportBreadcrumb();
    auto& sess = *m_subDCtrl->session();
    if (sess.wheelArchEnvelopes.empty()) {
        onGenerateWheelArches(sess.wheelArchParams, sess.keepOutOptions.minClearanceMm, sess.keepOutOptions.includeThickness);
    }
    if (m_workflowCards) {
        m_workflowCards->showKeepOutCard(
            sess.keepOutEntityIds.values(),
            sess.keepOutOptions.minClearanceMm,
            static_cast<int>(sess.lastKeepOutResult.violatingVertices.size()),
            sess.lastKeepOutResult.minEffectiveClearanceMm,
            sess.keepOutGlowActive,
            sess.wheelArchParams,
            sess.wheelArchEnabled);
    }
    updateStatus(QStringLiteral("Keep-Out Guard & 4 Wheel Arch Envelopes (Q4) opened."));
}

void SurfaceWorkflowController::onGenerateWheelArches(const SubDCore::WheelArchParams& params,
                                                      double minClrMm, bool includeThick)
{
    if (!m_subDCtrl || !m_subDCtrl->session()) return;
    auto sess = m_subDCtrl->session();
    TubeCAD::App::SurfaceKeepOutTool tool(sess);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("minClearanceMm"), minClrMm);
    tool.onPropertyChanged(QStringLiteral("includeThickness"), includeThick);
    tool.onPropertyChanged(QStringLiteral("enableWheelArches"), true);
    tool.onPropertyChanged(QStringLiteral("tireOdMm"), params.tireOdMm);
    tool.onPropertyChanged(QStringLiteral("tireWidthMm"), params.tireWidthMm);
    tool.onPropertyChanged(QStringLiteral("bumpMm"), params.bumpMm);
    tool.onPropertyChanged(QStringLiteral("reboundMm"), params.reboundMm);
    tool.onPropertyChanged(QStringLiteral("frontSteerDeg"), params.frontSteerDeg);
    tool.onPropertyChanged(QStringLiteral("rearSteerDeg"), params.rearSteerDeg);
    tool.onPropertyChanged(QStringLiteral("runAutoPushOut"), false);

    const auto val = tool.validate();
    if (!val.valid) {
        const QString msg = val.diagnostics.empty()
            ? QStringLiteral("ERR_INVALID_WHEEL_ARCH_PARAMS")
            : QStringLiteral("%1: %2").arg(val.diagnostics.front().code, val.diagnostics.front().message);
        if (m_workflowCards) {
            m_workflowCards->updateKeepOutStatus(sess->keepOutEntityIds.values(),
                                                 sess->lastKeepOutResult.minEffectiveClearanceMm,
                                                 static_cast<int>(sess->lastKeepOutResult.violatingVertices.size()), msg);
        }
        updateStatus(msg);
        return;
    }
    if (tool.commit()) {
        if (m_analysisOverlay) m_analysisOverlay->setWheelArchEnvelopes(sess->wheelArchEnvelopes);
        refreshKeepOutEvaluation(sess->keepOutGlowActive);
        if (m_workflowCards) {
            m_workflowCards->updateKeepOutStatus(sess->keepOutEntityIds.values(),
                                                 sess->lastKeepOutResult.minEffectiveClearanceMm,
                                                 static_cast<int>(sess->lastKeepOutResult.violatingVertices.size()));
        }
        updateStatus(tool.liveMetricText());
    }
}

void SurfaceWorkflowController::onAutoPushOut(double minClrMm, bool includeThick)
{
    if (!m_subDCtrl || !m_subDCtrl->session()) return;
    auto sess = m_subDCtrl->session();
    TubeCAD::App::SurfaceKeepOutTool tool(sess);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("minClearanceMm"), minClrMm);
    tool.onPropertyChanged(QStringLiteral("includeThickness"), includeThick);
    tool.onPropertyChanged(QStringLiteral("enableWheelArches"), sess->wheelArchEnabled);
    tool.onPropertyChanged(QStringLiteral("runAutoPushOut"), true);
    if (tool.commit()) {
        sess->checkCageSelfIntersection();
        m_subDCtrl->syncOverlayTopology();
        m_subDCtrl->syncHeaderAndStatus();
        onCageEditedNotifyWorker();
        refreshKeepOutEvaluation(sess->keepOutGlowActive);
        if (m_workflowCards) {
            m_workflowCards->updateKeepOutStatus(sess->keepOutEntityIds.values(),
                                                 sess->lastKeepOutResult.minEffectiveClearanceMm,
                                                 static_cast<int>(sess->lastKeepOutResult.violatingVertices.size()));
        }
        updateStatus(tool.liveMetricText());
    }
}

void SurfaceWorkflowController::onToggleKeepOutGlow(bool enabled)
{
    if (!m_subDCtrl || !m_subDCtrl->session()) return;
    auto& sess = *m_subDCtrl->session();
    sess.keepOutGlowActive = enabled;
    if (m_workflowCards) m_workflowCards->setKeepOutGlowChecked(enabled);
    if (enabled) {
        if (!sess.keepOutEngine.isReady()) rebuildKeepOutObstacles();
        refreshKeepOutEvaluation(true);
    } else if (m_analysisOverlay) {
        m_analysisOverlay->clearSurfaceColorOverlay();
        refreshActiveColorOverlay();
    }
    updateStatus(QStringLiteral("Keep-Out Clearance Glow [K]: %1").arg(enabled ? QStringLiteral("ON") : QStringLiteral("OFF")));
}

void SurfaceWorkflowController::openShrinkWrapCard()
{
    if (!m_subDCtrl) return;
    if (!m_subDCtrl->isInSubDEditMode()) m_subDCtrl->enterSubDEditMode(-1);
    hideAllWorkflowCards();
    hideViewportBreadcrumb();
    const auto& sess = *m_subDCtrl->session();
    if (m_workflowCards) {
        const bool hasWave2Lod = sess.wave2Ext.multiResLod.has_value() && sess.wave2Ext.multiResLod->activeEditLevel > 0;
        m_workflowCards->showShrinkWrapCard(
            sess.shrinkWrapOptions.bakeLevel1Offset,
            (sess.shrinkWrapOptions.smoothFitRatio >= 0.0) ? sess.shrinkWrapOptions.smoothFitRatio : 0.50,
            sess.lastShrinkWrapResult.deviationMap.rmsMm,
            sess.lastShrinkWrapResult.deviationMap.p95Mm,
            sess.lastShrinkWrapResult.deviationMap.maxMm,
            sess.preShrinkWrapL0Cage.has_value() || hasWave2Lod);
        if (hasWave2Lod && sess.wave2Ext.multiResLod->activeEditLevel == 2) {
            m_workflowCards->setShrinkWrapLevel(2);
        }
    }
    updateStatus(QStringLiteral("Shrink Wrap (L0 Fast / L1 Detail Bake + Hybrid Pin/Free-Pull) opened."));
}

void SurfaceWorkflowController::onRunShrinkWrap(bool isL1, double smoothFitRatio, double maxSearchMm,
                                                bool respectPinFreePull, bool excludeHoles, bool respectSymmetry)
{
    if (!m_subDCtrl || !m_subDCtrl->session()) return;
    auto sess = m_subDCtrl->session();
    TubeCAD::App::SurfaceShrinkWrapTool tool(sess);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("level"), isL1 ? 1 : 0);
    tool.onPropertyChanged(QStringLiteral("smoothFitRatio"), smoothFitRatio);
    tool.onPropertyChanged(QStringLiteral("maxSearchDistMm"), maxSearchMm);
    tool.onPropertyChanged(QStringLiteral("respectPinFreePull"), respectPinFreePull);
    tool.onPropertyChanged(QStringLiteral("excludeHoles"), excludeHoles);
    tool.onPropertyChanged(QStringLiteral("respectSymmetry"), respectSymmetry);
    if (tool.commit()) {
        m_subDCtrl->syncOverlayTopology();
        m_subDCtrl->syncHeaderAndStatus();
        onCageEditedNotifyWorker();
        const auto& dev = sess->lastShrinkWrapResult.deviationMap;
        if (m_workflowCards) {
            m_workflowCards->updateShrinkWrapMetrics(dev.rmsMm, dev.p95Mm, dev.maxMm, tool.liveMetricText());
            m_workflowCards->setShrinkWrapClearEnabled(sess->preShrinkWrapL0Cage.has_value());
        }
        if (m_inspectionStrip) m_inspectionStrip->setColorMode(TubeCAD::UI::SurfaceColorOverlayMode::Heatmap);
        updateStatus(tool.liveMetricText());
    } else {
        if (m_workflowCards) m_workflowCards->updateShrinkWrapMetrics(0.0, 0.0, 0.0, tool.liveMetricText());
        updateStatus(tool.liveMetricText());
    }
}

void SurfaceWorkflowController::onClearShrinkWrapToL0()
{
    if (!m_subDCtrl || !m_subDCtrl->session()) return;
    auto sess = m_subDCtrl->session();
    TubeCAD::App::SurfaceShrinkWrapTool tool(sess);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("clearToL0"), true);
    if (tool.commit()) {
        sess->checkCageSelfIntersection();
        m_subDCtrl->syncOverlayTopology();
        m_subDCtrl->syncHeaderAndStatus();
        onCageEditedNotifyWorker();
        if (m_workflowCards) m_workflowCards->updateShrinkWrapMetrics(0.0, 0.0, 0.0, tool.liveMetricText());
        refreshActiveColorOverlay();
        updateStatus(tool.liveMetricText());
    }
}

void SurfaceWorkflowController::openThickenCard()
{
    if (!m_subDCtrl) return;
    if (!m_subDCtrl->isInSubDEditMode()) m_subDCtrl->enterSubDEditMode(-1);
    hideAllWorkflowCards();
    hideViewportBreadcrumb();
    if (!m_thickenCard) return;
    const auto& sess = *m_subDCtrl->session();
    TubeCAD::UI::SurfaceThickenDiagView dv;
    dv.thicknessMm = sess.thickenOptions.thicknessMm;
    dv.minThicknessMm = sess.lastThickenResult.ok ? sess.lastThickenResult.minMeasuredThicknessMm : dv.thicknessMm;
    dv.meanThicknessMm = sess.lastThickenResult.ok ? sess.lastThickenResult.meanMeasuredThicknessMm : dv.thicknessMm;
    dv.inward = sess.thickenOptions.inward;
    dv.rimProfile = static_cast<int>(sess.thickenOptions.rimProfile);
    dv.moldClearanceOffsetMm = sess.thickenOptions.moldClearanceOffsetMm;
    dv.warnClamped = sess.lastThickenResult.warnClamped;
    dv.clampedVertexIndices = sess.lastThickenResult.clampedVertexIndices;
    dv.perVertexThicknessMm = sess.lastThickenResult.perVertexThicknessMm;
    m_thickenCard->setThickenDiagnostics(dv);
    if (m_viewportHost) m_thickenCard->repositionInParent(m_viewportHost->rect());
    m_thickenCard->show();
    m_thickenCard->raise();
    updateStatus(QStringLiteral("Diagnostic Thicken opened (Default: Soft Bevel 2.5 · Mold Clearance Offset)."));
}

void SurfaceWorkflowController::onApplyThicken(double thicknessMm, bool inward, int rimProfile, double moldOffsetMm)
{
    if (!m_subDCtrl || !m_subDCtrl->session()) return;
    auto sess = m_subDCtrl->session();
    TubeCAD::App::SurfaceDiagnosticThickenTool tool(sess);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("thicknessMm"), thicknessMm);
    tool.onPropertyChanged(QStringLiteral("inward"), inward);
    tool.onPropertyChanged(QStringLiteral("rimProfile"), rimProfile);
    tool.onPropertyChanged(QStringLiteral("moldClearanceOffsetMm"), moldOffsetMm);
    if (tool.commit()) {
        const auto& res = sess->lastThickenResult;
        TubeCAD::UI::SurfaceThickenDiagView dv;
        dv.thicknessMm = thicknessMm;
        dv.minThicknessMm = res.minMeasuredThicknessMm;
        dv.meanThicknessMm = res.meanMeasuredThicknessMm;
        dv.inward = inward;
        dv.rimProfile = rimProfile;
        dv.moldClearanceOffsetMm = moldOffsetMm;
        dv.warnClamped = res.warnClamped;
        dv.clampedVertexIndices = res.clampedVertexIndices;
        dv.perVertexThicknessMm = res.perVertexThicknessMm;
        if (m_thickenCard) m_thickenCard->setThickenDiagnostics(dv);
        if (m_analysisOverlay) m_analysisOverlay->setClampedVertices(sess->activeCage, res.clampedVertexIndices);
        if (m_inspectionStrip) {
            m_inspectionStrip->setTopoStats(countExtraordinaryVertices(sess->activeCage),
                                            static_cast<int>(sess->lastSelfIntersect.invalidFaceIndices.size()),
                                            static_cast<int>(res.clampedVertexIndices.size()));
            handleViewportResized();
        }
        updateStatus(tool.liveMetricText());
    }
}

void SurfaceWorkflowController::onRemoveThicken()
{
    if (!m_subDCtrl || !m_subDCtrl->session()) return;
    auto sess = m_subDCtrl->session();
    TubeCAD::App::SurfaceDiagnosticThickenTool tool(sess);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("removeThicken"), true);
    if (tool.commit()) {
        if (m_analysisOverlay) m_analysisOverlay->clearClampedVertices();
        updateStatus(tool.liveMetricText());
    }
}

void SurfaceWorkflowController::onLocateWorstClamped(int vertexIndex)
{
    if (!m_subDCtrl || !m_subDCtrl->session() || !m_analysisOverlay) return;
    const auto& verts = m_subDCtrl->session()->activeCage.vertices();
    if (vertexIndex < 0 || vertexIndex >= static_cast<int>(verts.size())) return;
    m_analysisOverlay->focusCameraOnPoint(verts[static_cast<size_t>(vertexIndex)], 45.0);
    m_subDCtrl->setSelectedVertices({vertexIndex});
    updateStatus(QStringLiteral("[Locate Worst] Focused camera on clamped vertex v%1.").arg(vertexIndex));
}

} // namespace TubeCAD::AppShell
