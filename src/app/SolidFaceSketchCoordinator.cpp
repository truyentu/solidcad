/**
 * @file SolidFaceSketchCoordinator.cpp
 * @brief Implements SOLIDWORKS-style 3D Solid Face & Sharp-Edge hover/click highlight, floating context pill & Instant3D binding
 */

#include "SolidFaceSketchCoordinator.h"
#include <QGuiApplication>

#include "DatumSelectionCoordinator.h"
#include "FinishedSketchViewportController.h"
#include "PlaneContextToolbar.h"
#include "SelectOtherAndGestureController.h"
#include "SketchSessionController.h"
#include "ViewAndShortcutController.h"
#include "viewer/DatumPointOverlay.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/SolidFaceSelectionOverlay.h"
#include "viewer/SolidFeaturePreviewOverlay.h"
#include "viewer/SolidWorksViewportInteraction.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>

#include <BRepBndLib.hxx>
#include <BRepIntCurveSurface_Inter.hxx>
#include <Bnd_Box.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Dir.hxx>
#include <gp_Lin.hxx>
#include <gp_Pnt.hxx>

#include <QEvent>
#include <QMouseEvent>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

namespace {

struct SolidFaceRayHit {
    bool valid = false;
    int featureId = -1;
    int bodyId = -1;
    int faceIndex = -1;
    double rayT = 1e30;
    QString bodyName;
    TopoDS_Face face;
};

struct SharpEdgeIdleHit {
    bool valid = false;
    int featureId = -1;
    int bodyId = -1;
    int edgeIndex1Based = 1;
    QString bodyName;
    TopoDS_Shape ownerShape;
    TopoDS_Edge edge;
};

bool viewportScreenToWorldRay(VTKViewerWidget* vtk, const QPoint& qtPos,
                              Eigen::Vector3d& outO, Eigen::Vector3d& outD)
{
    vtkRenderer* ren = vtk ? vtk->getRenderer() : nullptr;
    if (!ren || vtk->height() <= 0) return false;
    const double dpr = vtk->devicePixelRatioF();
    const double vx = qtPos.x() * dpr;
    const double vy = (vtk->height() - 1.0 - qtPos.y()) * dpr;
    ren->SetDisplayPoint(vx, vy, 0.0); ren->DisplayToWorld(); double nw[4] = {0, 0, 0, 0}; ren->GetWorldPoint(nw);
    ren->SetDisplayPoint(vx, vy, 1.0); ren->DisplayToWorld(); double fw[4] = {0, 0, 0, 0}; ren->GetWorldPoint(fw);
    if (std::abs(nw[3]) < 1e-9 || std::abs(fw[3]) < 1e-9) return false;
    outO = Eigen::Vector3d(nw[0] / nw[3], nw[1] / nw[3], nw[2] / nw[3]);
    const Eigen::Vector3d diff = Eigen::Vector3d(fw[0] / fw[3], fw[1] / fw[3], fw[2] / fw[3]) - outO;
    if (!diff.allFinite() || diff.norm() <= 1e-9) return false;
    outD = diff.normalized();
    return true;
}

double screenPxToWorldTol(VTKViewerWidget* vtk, const Eigen::Vector3d& refWorld, double tolPx)
{
    vtkRenderer* ren = vtk ? vtk->getRenderer() : nullptr;
    if (!ren || vtk->height() <= 0) return 3.0;
    const double dpr = std::max(0.5, vtk->devicePixelRatioF());
    ren->SetWorldPoint(refWorld.x(), refWorld.y(), refWorld.z(), 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0, 0, 0}; ren->GetDisplayPoint(dp);
    ren->SetDisplayPoint(dp[0] + tolPx * dpr, dp[1], dp[2]);
    ren->DisplayToWorld();
    double wp[4] = {0, 0, 0, 1}; ren->GetWorldPoint(wp);
    if (std::abs(wp[3]) <= 1e-9) return 3.0;
    const Eigen::Vector3d p2(wp[0] / wp[3], wp[1] / wp[3], wp[2] / wp[3]);
    return std::clamp((p2 - refWorld).norm(), 0.5, 10.0);
}

SolidFaceRayHit pickClosestActiveBodyFace(TubeCAD::Model::PartDocument* doc,
                                          const Eigen::Vector3d& rayO, const Eigen::Vector3d& rayD)
{
    SolidFaceRayHit best;
    if (!doc) return best;
    const gp_Lin lin(gp_Pnt(rayO.x(), rayO.y(), rayO.z()), gp_Dir(rayD.x(), rayD.y(), rayD.z()));

    for (const auto& b : doc->bodyRegistry().activeBodies()) {
        if (b.shape.IsNull()) continue;
        const auto* feat = doc->feature(b.sourceFeatureId);
        const TopoDS_Shape& indexSpaceShape = (feat && feat->hasShape()) ? feat->shape() : b.shape;
        try {
            BRepIntCurveSurface_Inter inter;
            inter.Init(b.shape, lin, 1e-3);
            for (; inter.More(); inter.Next()) {
                const double w = inter.W();
                if (!std::isfinite(w) || w <= 1e-4 || w >= best.rayT) continue;
                const TopoDS_Face hitFace = inter.Face();
                int idx = 0, matchedIdx = -1;
                for (TopExp_Explorer exp(indexSpaceShape, TopAbs_FACE); exp.More(); exp.Next(), ++idx) {
                    if (exp.Current().IsSame(hitFace)) { matchedIdx = idx; break; }
                }
                if (matchedIdx < 0) continue;
                best.valid = true;
                best.featureId = b.sourceFeatureId;
                best.bodyId = b.bodyId;
                best.faceIndex = matchedIdx;
                best.rayT = w;
                best.bodyName = b.name;
                best.face = TopoDS::Face(TubeCAD::AppShell::Instant3DManipulatorOps::faceAtIndex(indexSpaceShape, matchedIdx));
            }
        } catch (const Standard_Failure&) {}
    }
    return best;
}

SharpEdgeIdleHit pickClosestSharpSolidEdge(VTKViewerWidget* vtk,
                                           TubeCAD::Model::PartDocument* doc,
                                           const Eigen::Vector3d& rayO,
                                           const Eigen::Vector3d& rayD,
                                           double frontFaceT)
{
    SharpEdgeIdleHit best;
    if (!doc || !vtk) return best;
    double bestDistMm = 1e30;

    for (const auto& b : doc->bodyRegistry().activeBodies()) {
        if (b.shape.IsNull()) continue;
        Bnd_Box box; BRepBndLib::Add(b.shape, box);
        if (box.IsVoid()) continue;
        double x0, y0, z0, x1, y1, z1; box.Get(x0, y0, z0, x1, y1, z1);
        const Eigen::Vector3d center(0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1));
        const double tolMm = screenPxToWorldTol(vtk, center, 8.0);
        const auto eh = TubeCAD::Model::SolidEdgeSelector::pickClosestEdgeAlongRay(b.shape, rayO, rayD, tolMm);
        if (!eh.valid || eh.edge.IsNull() || eh.rayDistanceMm >= bestDistMm) continue;
        if (std::isfinite(frontFaceT) && eh.rayParamT > frontFaceT + std::max(2.0, tolMm * 1.4)) continue;

        const auto* feat = doc->feature(b.sourceFeatureId);
        const TopoDS_Shape& ownerShape = (feat && feat->hasShape()) ? feat->shape() : b.shape;
        TubeCAD::AppShell::SelectedSolidEdgeContext probeCtx;
        if (!TubeCAD::AppShell::Instant3DManipulatorOps::buildSharpEdgeContext(
                ownerShape, b.sourceFeatureId, b.bodyId, eh.edge, probeCtx)) {
            continue;
        }
        bestDistMm = eh.rayDistanceMm;
        best = {true, b.sourceFeatureId, b.bodyId, eh.edgeIndex1Based, b.name, ownerShape, eh.edge};
    }
    return best;
}

} // namespace

SolidFaceSketchCoordinator::SolidFaceSketchCoordinator(Deps deps, QObject* parent)
    : QObject(parent)
    , m_deps(std::move(deps))
{
    if (m_deps.vtkWidget && m_deps.vtkWidget->getRenderer()) {
        m_overlay = std::make_unique<SolidFaceSelectionOverlay>(m_deps.vtkWidget->getRenderer(), this);
        m_edgeOverlay = std::make_unique<SolidFeaturePreviewOverlay>(m_deps.vtkWidget->getRenderer(), this);
        m_deps.vtkWidget->installEventFilter(this);
    }
    m_hoverTimer.start();

    if (m_deps.datumSelection) {
        if (PlaneContextToolbar* bar = m_deps.datumSelection->planeContextToolbar()) {
            connect(bar, &PlaneContextToolbar::solidFaceSketchRequested, this, [this]() {
                if (!m_selectedPlanarGeom.has_value() || !m_deps.sketchSession) return;
                const auto pl = *m_selectedPlanarGeom;
                const QString lbl = m_selectedFaceCtx.has_value() ? m_selectedFaceCtx->label : tr("Solid Face");
                const int hostFeatId = m_selectedFaceCtx.has_value() ? m_selectedFaceCtx->featureId : -1;
                const auto faceRef = m_selectedFaceCtx.has_value() ? m_selectedFaceCtx->faceRef : TubeCAD::Model::TopoRef{};
                if (auto* b = m_deps.datumSelection ? m_deps.datumSelection->planeContextToolbar() : nullptr) b->dismiss();
                clearFaceSelection();
                m_deps.sketchSession->createSketchOnSolidFacePlane(pl, lbl, hostFeatId, faceRef);
            });
            connect(bar, &PlaneContextToolbar::solidFaceNormalToRequested, this, [this]() {
                if (m_deps.viewController) m_deps.viewController->triggerNormalTo();
            });
            connect(bar, &PlaneContextToolbar::solidFaceSliceStlRequested, this, [this]() {
                if (!m_selectedPlanarGeom.has_value() || !m_deps.sliceStlOnFacePlane) return;
                const QString lbl = m_selectedFaceCtx.has_value() ? m_selectedFaceCtx->label : tr("Solid Face");
                m_deps.sliceStlOnFacePlane(*m_selectedPlanarGeom, lbl);
            });
            connect(bar, &PlaneContextToolbar::solidEdgeInstantModeRequested, this, [this](int modeIdx) {
                if (!m_selectedEdgeCtx.has_value()) return;
                m_preferredEdgeMode = static_cast<TubeCAD::AppShell::EdgeInstantMode>(std::clamp(modeIdx, 0, 2));
                m_selectedEdgeCtx->mode = m_preferredEdgeMode;
                if (auto* b = m_deps.datumSelection ? m_deps.datumSelection->planeContextToolbar() : nullptr) {
                    b->showForSolidEdge(m_selectedEdgeCtx->label, modeIdx);
                }
                if (m_deps.selectGestureController) {
                    m_deps.selectGestureController->setSelectedSolidEdgeForInstant3D(m_selectedEdgeCtx);
                }
            });
        }
        connect(m_deps.datumSelection, &DatumSelectionCoordinator::planeSelectionChanged, this, [this](int plId) {
            if (plId != 0) clearFaceSelection();
        });
    }
    if (m_deps.sketchSession) {
        connect(m_deps.sketchSession, &SketchSessionController::sketchModeEntered,
                this, &SolidFaceSketchCoordinator::clearFaceSelection);
    }
    if (m_deps.partDocument) {
        connect(m_deps.partDocument, &TubeCAD::Model::PartDocument::recomputeFinished, this, [this]() {
            if (m_overlay) m_overlay->clearAll();
            if (m_edgeOverlay) m_edgeOverlay->clearEdgeHighlights();
        });
    }
}

SolidFaceSketchCoordinator::~SolidFaceSketchCoordinator()
{
    if (m_deps.vtkWidget) m_deps.vtkWidget->removeEventFilter(this);
    m_edgeOverlay.reset();
    m_overlay.reset();
}

bool SolidFaceSketchCoordinator::isIdle3DMode() const
{
    if (!m_deps.vtkWidget || !m_deps.vtkWidget->isFeatureShapeVisible()) return false;
    if (m_deps.isSketchModeActive && m_deps.isSketchModeActive()) return false;
    if (m_deps.isWorkbenchToolActive && m_deps.isWorkbenchToolActive()) return false;
    if (m_deps.sketchSession && m_deps.sketchSession->isPendingPlaneSelection()) return false;
    if (m_deps.vtkWidget->isPickingEnabled() || m_deps.vtkWidget->isSnapEnabled() ||
        m_deps.vtkWidget->isSegmentModeEnabled()) return false;
    return true;
}

void SolidFaceSketchCoordinator::qtToVtkDisplay(const QPoint& qtPos, int& vtkX, int& vtkY) const
{
    if (!m_deps.vtkWidget) { vtkX = 0; vtkY = 0; return; }
    const double dpr = m_deps.vtkWidget->devicePixelRatioF();
    vtkX = static_cast<int>(std::lround(qtPos.x() * dpr));
    vtkY = static_cast<int>(std::lround((m_deps.vtkWidget->height() - 1.0 - qtPos.y()) * dpr));
}

void SolidFaceSketchCoordinator::clearFaceSelection()
{
    m_selectedFaceCtx.reset();
    m_selectedEdgeCtx.reset();
    m_selectedPlanarGeom.reset();
    if (m_overlay) m_overlay->clearAll();
    if (m_edgeOverlay) m_edgeOverlay->clearEdgeHighlights();
    if (m_deps.sketchSession && m_deps.sketchSession->hasPreselectedSolidFacePlane()) {
        m_deps.sketchSession->clearPreselectedSolidFacePlane();
    }
    if (m_deps.selectGestureController) {
        m_deps.selectGestureController->setSelectedSolidFaceForInstant3D(std::nullopt);
        m_deps.selectGestureController->setSelectedSolidEdgeForInstant3D(std::nullopt);
    }
    if (m_onIdleMeasured) m_onIdleMeasured(TopoDS_Shape(), 0, QString(), Eigen::Vector3d::Zero(), false);
}

bool SolidFaceSketchCoordinator::handleSolidBodyClicked(const QPoint& vpPos, int vtkScreenX, int vtkScreenY)
{
    Q_UNUSED(vtkScreenX); Q_UNUSED(vtkScreenY);
    if (m_deps.finishedSketchController &&
        m_deps.finishedSketchController->hitTestSketchAtQtPos(vpPos, 10.0) >= 0) {
        return false;
    }
    Eigen::Vector3d rayO, rayD;
    SolidFaceRayHit hit;
    SharpEdgeIdleHit edgeHit;
    if (m_deps.partDocument && viewportScreenToWorldRay(m_deps.vtkWidget, vpPos, rayO, rayD)) {
        hit = pickClosestActiveBodyFace(m_deps.partDocument, rayO, rayD);
        edgeHit = pickClosestSharpSolidEdge(m_deps.vtkWidget, m_deps.partDocument, rayO, rayD, hit.rayT);
    }

    // Priority: Sharp 3D Edge (<= 8 px) > Solid Face (for Instant3D Fillet R / Chamfer D / D1xD2!)
    if (edgeHit.valid && edgeHit.featureId >= 0) {
        const auto* eFeat = m_deps.partDocument ? m_deps.partDocument->feature(edgeHit.featureId) : nullptr;
        const TopoDS_Shape& ownerShape = (eFeat && eFeat->hasShape()) ? eFeat->shape() : edgeHit.ownerShape;
        TubeCAD::AppShell::SelectedSolidEdgeContext eCtx;
        if (TubeCAD::AppShell::Instant3DManipulatorOps::buildSharpEdgeContext(
                ownerShape, edgeHit.featureId, edgeHit.bodyId, edgeHit.edge, eCtx,
                eFeat ? eFeat->shapeHistory() : nullptr)) {
            eCtx.mode = m_preferredEdgeMode;
            eCtx.label = QStringLiteral("%1 · Edge #%2")
                .arg(edgeHit.bodyName.isEmpty() ? QStringLiteral("Solid") : edgeHit.bodyName)
                .arg(edgeHit.edgeIndex1Based);
            m_selectedFaceCtx.reset();
            m_selectedPlanarGeom.reset();
            m_selectedEdgeCtx = eCtx;

            if (m_deps.finishedSketchController) m_deps.finishedSketchController->selectSketchHighlightOnly(-1);
            if (m_deps.selectFeatureEverywhere) m_deps.selectFeatureEverywhere(edgeHit.featureId, edgeHit.bodyId);
            if (m_overlay) m_overlay->clearAll();
            if (m_edgeOverlay) { m_edgeOverlay->setHoveredEdge(TopoDS_Edge()); m_edgeOverlay->setSelectedEdges({edgeHit.edge}); }
            if (m_deps.sketchSession) m_deps.sketchSession->clearPreselectedSolidFacePlane();
            if (m_deps.datumSelection && m_deps.datumSelection->planeContextToolbar() && isIdle3DMode()) {
                m_deps.datumSelection->planeContextToolbar()->showForSolidEdge(eCtx.label, static_cast<int>(eCtx.mode));
            }
            if (m_deps.selectGestureController) {
                m_deps.selectGestureController->setSelectedSolidEdgeForInstant3D(eCtx);
            }
            if (m_onIdleMeasured) {
                const bool ctrl = (QGuiApplication::keyboardModifiers() & Qt::ControlModifier) != 0;
                m_onIdleMeasured(edgeHit.edge, 1, eCtx.label, Eigen::Vector3d::Zero(), ctrl);
            }
            if (m_deps.statusCallback) {
                m_deps.statusCallback(tr("Selected %1 — drag Instant3D arrow (or type value + Enter) for Fillet R / Chamfer")
                                          .arg(eCtx.label));
            }
            return true;
        }
    }

    if (!hit.valid || hit.featureId < 0) {
        clearFaceSelection();
        if (m_deps.datumSelection) m_deps.datumSelection->clearAllSelections();
        if (m_deps.finishedSketchController) m_deps.finishedSketchController->selectSketchHighlightOnly(-1);
        if (m_deps.viewController) { m_deps.viewController->setSelectedPlaneId(0); m_deps.viewController->clearBreadcrumbs(); }
        if (m_deps.selectGestureController) m_deps.selectGestureController->setSelectedFeatureForInstant3D(-1);
        return false;
    }

    m_selectedEdgeCtx.reset();
    if (m_edgeOverlay) m_edgeOverlay->clearEdgeHighlights();
    if (m_deps.finishedSketchController) m_deps.finishedSketchController->selectSketchHighlightOnly(-1);
    if (m_deps.selectFeatureEverywhere) m_deps.selectFeatureEverywhere(hit.featureId, hit.bodyId);
    if (m_overlay) m_overlay->setSelectedFace(hit.face);

    auto* feat = m_deps.partDocument->feature(hit.featureId);
    Eigen::Vector3d centroid = Eigen::Vector3d::Zero(), normal = Eigen::Vector3d::UnitZ();
    bool isPlanar = false;
    const TopoDS_Shape ownerShape = (feat && feat->hasShape()) ? feat->shape() : TopoDS_Shape();
    TubeCAD::AppShell::Instant3DManipulatorOps::computeFaceCentroidAndNormal(
        ownerShape, hit.faceIndex, centroid, normal, isPlanar);

    const QString baseLabel = hit.bodyName.isEmpty() ? QStringLiteral("Solid") : hit.bodyName;
    const QString faceLabel = isPlanar
        ? QStringLiteral("%1 · Face #%2").arg(baseLabel).arg(hit.faceIndex + 1)
        : QStringLiteral("%1 · Curved Face #%2").arg(baseLabel).arg(hit.faceIndex + 1);

    const TubeCAD::Model::TopoRef hitFaceRef = (!hit.face.IsNull() && !ownerShape.IsNull())
        ? TubeCAD::Model::TopoRefResolver::captureFaceRef(
              hit.bodyId, hit.featureId, TubeCAD::Model::TopoRole::GenericFace, -1,
              hit.face, ownerShape, feat ? feat->shapeHistory() : nullptr)
        : TubeCAD::Model::TopoRef{};
    TubeCAD::AppShell::SelectedSolidFaceContext ctx{
        hit.featureId, hit.bodyId, hit.faceIndex, isPlanar, centroid, normal, faceLabel, hitFaceRef};
    m_selectedFaceCtx = ctx;

    TubeCAD::Geometry::Plane sketchPlane;
    if (isPlanar && TubeCAD::AppShell::Instant3DManipulatorOps::extractPlanarSketchFrameFromFace(
                        ownerShape, hit.faceIndex, sketchPlane)) {
        m_selectedPlanarGeom = sketchPlane;
        if (m_deps.sketchSession) m_deps.sketchSession->setPreselectedSolidFacePlane(sketchPlane, faceLabel, hit.featureId, hitFaceRef);
        if (m_deps.viewController) m_deps.viewController->setSelectedSolidFacePlane(sketchPlane, faceLabel);
        if (m_deps.datumSelection && m_deps.datumSelection->planeContextToolbar() && isIdle3DMode()) {
            m_deps.datumSelection->planeContextToolbar()->showForSolidFace(faceLabel);
        }
        if (m_deps.statusCallback) {
            m_deps.statusCallback(tr("Selected %1 — click [Sketch], double-click face, drag Instant3D arrow, or type value")
                                      .arg(faceLabel));
        }
    } else {
        m_selectedPlanarGeom.reset();
        if (m_deps.sketchSession) m_deps.sketchSession->clearPreselectedSolidFacePlane();
        if (m_deps.datumSelection && m_deps.datumSelection->planeContextToolbar()) {
            m_deps.datumSelection->planeContextToolbar()->dismiss();
        }
        if (m_deps.statusCallback) {
            m_deps.statusCallback(tr("Selected %1 (curved surface — select a flat face to create a 2D Sketch)").arg(faceLabel));
        }
    }

    if (m_deps.selectGestureController) {
        m_deps.selectGestureController->setSelectedSolidFaceForInstant3D(ctx);
    }
    if (m_onIdleMeasured && !hit.face.IsNull()) {
        const bool ctrl = (QGuiApplication::keyboardModifiers() & Qt::ControlModifier) != 0;
        m_onIdleMeasured(hit.face, 2, faceLabel, centroid, ctrl);
    }
    return true;
}

void SolidFaceSketchCoordinator::updateHoverAt(const QPoint& qtPos)
{
    if (!m_overlay) return;
    if (!isIdle3DMode()) {
        m_overlay->clearHover();
        if (m_edgeOverlay) m_edgeOverlay->setHoveredEdge(TopoDS_Edge());
        return;
    }

    if (m_deps.finishedSketchController &&
        m_deps.finishedSketchController->hitTestSketchAtQtPos(qtPos, 10.0) >= 0) {
        m_overlay->clearHover();
        if (m_edgeOverlay) m_edgeOverlay->setHoveredEdge(TopoDS_Edge());
        return;
    }

    int vx = 0, vy = 0;
    qtToVtkDisplay(qtPos, vx, vy);
    if (m_deps.datumPointOverlay &&
        (m_deps.datumPointOverlay->findPointAtScreenPos(vx, vy) >= 0 ||
         m_deps.datumPointOverlay->findAxisAtScreenPos(vx, vy) >= 0)) {
        m_overlay->clearHover();
        if (m_edgeOverlay) m_edgeOverlay->setHoveredEdge(TopoDS_Edge());
        return;
    }

    Eigen::Vector3d rayO, rayD;
    if (!m_deps.partDocument || !viewportScreenToWorldRay(m_deps.vtkWidget, qtPos, rayO, rayD)) {
        m_overlay->clearHover();
        if (m_edgeOverlay) m_edgeOverlay->setHoveredEdge(TopoDS_Edge());
        return;
    }

    const SolidFaceRayHit hit = pickClosestActiveBodyFace(m_deps.partDocument, rayO, rayD);
    const SharpEdgeIdleHit edgeHit = pickClosestSharpSolidEdge(m_deps.vtkWidget, m_deps.partDocument, rayO, rayD, hit.rayT);
    if (edgeHit.valid) {
        m_overlay->clearHover();
        if (m_edgeOverlay) m_edgeOverlay->setHoveredEdge(edgeHit.edge);
        return;
    }
    if (m_edgeOverlay) m_edgeOverlay->setHoveredEdge(TopoDS_Edge());

    if (!hit.valid) {
        m_overlay->clearHover();
        return;
    }

    if (m_deps.referencePlaneVis) {
        const double dpr = m_deps.vtkWidget->devicePixelRatioF();
        const auto plHit = m_deps.referencePlaneVis->pickPlaneAtScreenPos(vx, vy, dpr);
        if (plHit.planeId != 0 &&
            !SolidWorksGestureClassifier::isPlaneOccludedBySolid(
                true, plHit.isBorderOrLabel, plHit.rayDepth, hit.rayT, plHit.planeId < 0)) {
            m_overlay->clearHover();
            return;
        }
    }

    m_overlay->setHoveredFace(hit.face);
}

bool SolidFaceSketchCoordinator::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_deps.vtkWidget || !event) return QObject::eventFilter(watched, event);

    if (event->type() == QEvent::Leave) {
        if (m_overlay) m_overlay->clearHover();
        if (m_edgeOverlay) m_edgeOverlay->setHoveredEdge(TopoDS_Edge());
        return false;
    }

    if (event->type() == QEvent::MouseMove) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->buttons() == Qt::NoButton && m_hoverTimer.elapsed() >= 30) {
            m_hoverTimer.restart();
            updateHoverAt(me->position().toPoint());
        }
        return false;
    }

    if (event->type() == QEvent::MouseButtonDblClick) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton && isIdle3DMode() && m_deps.partDocument && m_deps.sketchSession) {
            const QPoint pos = me->position().toPoint();
            if (m_deps.finishedSketchController &&
                m_deps.finishedSketchController->hitTestSketchAtQtPos(pos, 12.0) >= 0) {
                return false;
            }
            int vx = 0, vy = 0;
            qtToVtkDisplay(pos, vx, vy);
            Eigen::Vector3d rayO, rayD;
            if (viewportScreenToWorldRay(m_deps.vtkWidget, pos, rayO, rayD)) {
                const SolidFaceRayHit hit = pickClosestActiveBodyFace(m_deps.partDocument, rayO, rayD);
                if (hit.valid) {
                    bool planeInFront = false;
                    if (m_deps.referencePlaneVis) {
                        const auto plHit = m_deps.referencePlaneVis->pickPlaneAtScreenPos(
                            vx, vy, m_deps.vtkWidget->devicePixelRatioF());
                        planeInFront = (plHit.planeId != 0) &&
                            !SolidWorksGestureClassifier::isPlaneOccludedBySolid(
                                true, plHit.isBorderOrLabel, plHit.rayDepth, hit.rayT, plHit.planeId < 0);
                    }
                    if (!planeInFront) {
                        auto* feat = m_deps.partDocument->feature(hit.featureId);
                        TubeCAD::Geometry::Plane sketchPlane;
                        if (feat && feat->hasShape() &&
                            TubeCAD::AppShell::Instant3DManipulatorOps::extractPlanarSketchFrameFromFace(
                                feat->shape(), hit.faceIndex, sketchPlane)) {
                            const QString lbl = QStringLiteral("%1 · Face #%2")
                                .arg(hit.bodyName.isEmpty() ? QStringLiteral("Solid") : hit.bodyName)
                                .arg(hit.faceIndex + 1);
                            const auto dblRef = TubeCAD::Model::TopoRefResolver::captureFaceRef(
                                hit.bodyId, hit.featureId, TubeCAD::Model::TopoRole::GenericFace, -1,
                                hit.face, feat->shape(), feat->shapeHistory());
                            if (m_deps.datumSelection) m_deps.datumSelection->dismissPlaneToolbarOnly();
                            clearFaceSelection();
                            m_deps.sketchSession->createSketchOnSolidFacePlane(sketchPlane, lbl, hit.featureId, dblRef);
                            return true;
                        }
                    }
                }
            }
        }
    }

    return QObject::eventFilter(watched, event);
}
