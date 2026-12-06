/**
 * @file SketchSessionController.cpp
 * @brief Implements 2D parametric sketch entry/exit, plane/face selection, and drawing tool dispatch
 */

#include "SketchSessionController.h"

#include "FusionShellController.h"
#include "SketchFabController.h"
#include "ui/SketchToolbar.h"
#include "viewer/VTKViewerWidget.h"

#include <QMessageBox>
#include <QWidget>

#ifdef TUBECAD_NEW_MODEL
#include "ui/FeatureTreeWidget.h"
#include "viewer/DocumentSketchesOverlay.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Pln.hxx>
#include <vtkCamera.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#endif

SketchSessionController::SketchSessionController(Deps deps, QObject* parent)
    : QObject(parent), m_deps(std::move(deps))
{
#ifdef TUBECAD_NEW_MODEL
    wireSignals();
#endif
}

SketchSessionController::~SketchSessionController() { shutdown(); }

void SketchSessionController::setDocumentSketchesOverlay(DocumentSketchesOverlay* overlay) {
#ifdef TUBECAD_NEW_MODEL
    m_documentSketchesOverlay = overlay;
#else
    Q_UNUSED(overlay);
#endif
}

void SketchSessionController::setPreselectedSolidFacePlane(
    const TubeCAD::Geometry::Plane& plane, const QString& label,
    int hostFeatureId, const TubeCAD::Model::TopoRef& faceRef) {
#ifdef TUBECAD_NEW_MODEL
    m_preselectedSolidFacePlane = plane; m_preselectedSolidFaceLabel = label;
    m_preselectedHostFeatureId = hostFeatureId; m_preselectedFaceRef = faceRef;
#else
    Q_UNUSED(plane); Q_UNUSED(label); Q_UNUSED(hostFeatureId); Q_UNUSED(faceRef);
#endif
}

void SketchSessionController::clearPreselectedSolidFacePlane() {
#ifdef TUBECAD_NEW_MODEL
    if (m_preselectedSolidFacePlane.has_value()) {
        m_preselectedSolidFacePlane.reset(); m_preselectedSolidFaceLabel.clear();
        m_preselectedHostFeatureId = -1; m_preselectedFaceRef = TubeCAD::Model::TopoRef{};
        emit preselectedSolidFaceCleared();
    }
#endif
}

bool SketchSessionController::hasPreselectedSolidFacePlane() const noexcept {
#ifdef TUBECAD_NEW_MODEL
    return m_preselectedSolidFacePlane.has_value();
#else
    return false;
#endif
}

void SketchSessionController::createSketchOnSolidFacePlane(
    const TubeCAD::Geometry::Plane& plane, const QString& label,
    int hostFeatureId, const TubeCAD::Model::TopoRef& faceRef) {
#ifdef TUBECAD_NEW_MODEL
    if (!m_deps.partDocument) return;
    capturePlanesVisibleIn3D();
    if (m_pendingPlaneSelection) finishPlaneSelectionUi();
    clearPreselectedSolidFacePlane();
    if (m_deps.cancelActiveToolsCallback) m_deps.cancelActiveToolsCallback();
    if (m_currentSketch) onCloseSketch();
    if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->clearSelection();
    createSketchOnPlane(plane, label.isEmpty() ? tr("Solid Face") : label, 0, hostFeatureId, faceRef);
#else
    Q_UNUSED(plane); Q_UNUSED(label); Q_UNUSED(hostFeatureId); Q_UNUSED(faceRef);
#endif
}

void SketchSessionController::shutdown() {
#ifdef TUBECAD_NEW_MODEL
    if (m_deps.sketchInteractorStyle) {
        m_deps.sketchInteractorStyle->SetSketch(nullptr);
        m_deps.sketchInteractorStyle->SetVisualizer(nullptr);
        m_deps.sketchInteractorStyle = nullptr;
    }
#endif
    m_currentSketch = nullptr; m_pendingPlaneSelection = false;
}

bool SketchSessionController::cancelPendingPlaneSelection() {
    if (!m_pendingPlaneSelection) return false;
#ifdef TUBECAD_NEW_MODEL
    finishPlaneSelectionUi();
#else
    m_pendingPlaneSelection = false;
#endif
    return true;
}

void SketchSessionController::teardownForReload() {
    cancelPendingPlaneSelection();
    if (m_currentSketch) onCloseSketch();
}

#ifdef TUBECAD_NEW_MODEL
void SketchSessionController::wireSignals()
{
    if (m_deps.referencePlaneVisualizer)
        connect(m_deps.referencePlaneVisualizer.data(), &ReferencePlaneVisualizer::planeSelected, this, &SketchSessionController::onPlaneSelected);
    if (m_deps.featureTreeWidget) {
        connect(m_deps.featureTreeWidget.data(), &FeatureTreeWidget::planeDoubleClicked, this, &SketchSessionController::onPlaneDoubleClicked);
        connect(m_deps.featureTreeWidget.data(), &FeatureTreeWidget::sketchDoubleClicked, this, &SketchSessionController::onEditSketch);
        connect(m_deps.featureTreeWidget.data(), &FeatureTreeWidget::deleteSketchRequested, this, &SketchSessionController::onDeleteSketchRequested);
    }
    if (m_deps.vtkWidget)
        connect(m_deps.vtkWidget.data(), &VTKViewerWidget::faceClicked, this, &SketchSessionController::onFaceSelected);
    if (m_deps.fusionShell)
        connect(m_deps.fusionShell.data(), &FusionShellController::finishSketchRequested, this, &SketchSessionController::onCloseSketch);
    if (m_deps.sketchInteractorStyle) {
        connect(m_deps.sketchInteractorStyle, &SketchInteractorStyle::sketchModified, this, [this]() {
            if (m_deps.sketchFabController) m_deps.sketchFabController->refreshSketchOverlay(false);
            else if (m_deps.sketchVisualizer) m_deps.sketchVisualizer->updateAll();
            updateFeatureVisualization();
        });
        connect(m_deps.sketchInteractorStyle, &SketchInteractorStyle::drawingStarted, this, [this]() { emit statusMessage(tr("Drawing...")); });
        connect(m_deps.sketchInteractorStyle, &SketchInteractorStyle::drawingEnded, this, [this]() { emit statusMessage(tr("Drawing completed")); });
    }
    if (m_deps.sketchFabController)
        connect(m_deps.sketchFabController.data(), &SketchFabController::sketchGeometryUpdated, this, &SketchSessionController::updateFeatureVisualization);
    if (m_deps.sketchToolbar) {
        connect(m_deps.sketchToolbar.data(), &SketchToolbar::closeSketch, this, &SketchSessionController::onCloseSketch);
        connect(m_deps.sketchToolbar.data(), &SketchToolbar::lineToolActivated, this, &SketchSessionController::onSketchLineTool);
        connect(m_deps.sketchToolbar.data(), &SketchToolbar::circleToolActivated, this, &SketchSessionController::onSketchCircleTool);
        connect(m_deps.sketchToolbar.data(), &SketchToolbar::rectangleToolActivated, this, &SketchSessionController::onSketchRectangleTool);
        connect(m_deps.sketchToolbar.data(), &SketchToolbar::arcToolActivated, this, &SketchSessionController::onSketchArcTool);
        connect(m_deps.sketchToolbar.data(), &SketchToolbar::trimToolActivated, this, &SketchSessionController::onSketchTrimTool);
        connect(m_deps.sketchToolbar.data(), &SketchToolbar::offsetToolActivated, this, &SketchSessionController::onSketchOffsetTool);
        connect(m_deps.sketchToolbar.data(), &SketchToolbar::smartDimensionToolActivated, this, &SketchSessionController::onSketchSmartDimensionTool);
    }
}

void SketchSessionController::capturePlanesVisibleIn3D()
{
    if (!m_pendingPlaneSelection && !m_currentSketch && m_deps.referencePlaneVisualizer) {
        m_planesVisibleIn3D = m_deps.referencePlaneVisualizer->isVisible();
    }
}

void SketchSessionController::finishPlaneSelectionUi()
{
    m_pendingPlaneSelection = false;
    if (m_deps.vtkWidget) m_deps.vtkWidget->setFaceSelectionModeEnabled(false);
    if (m_deps.referencePlaneVisualizer) {
        m_deps.referencePlaneVisualizer->exitSelectionMode();
        m_deps.referencePlaneVisualizer->setVisible(m_planesVisibleIn3D);
    }
    emit pendingPlaneSelectionChanged(false);
}

void SketchSessionController::handleSketchEscape()
{
    if (m_deps.sketchFabController && m_deps.sketchFabController->hasActiveTool()) { m_deps.sketchFabController->cancelActiveTool(); return; }
    if (!m_deps.sketchInteractorStyle) return;
    if (m_deps.sketchInteractorStyle->HasPendingOperation()) { m_deps.sketchInteractorStyle->CancelOperation(); emit statusMessage(tr("Operation cancelled")); return; }
    m_deps.sketchInteractorStyle->SetTool(SketchTool::None);
    emit statusMessage(tr("Tool deselected. Click Finish Sketch to exit."));
}

void SketchSessionController::onNewSketch()
{
    const int preSelPlaneId = (m_deps.referencePlaneVisualizer && m_deps.partDocument)
        ? m_deps.referencePlaneVisualizer->selectedPlaneId() : 0;
    const auto preSelFace = m_preselectedSolidFacePlane;
    const QString preSelFaceLabel = m_preselectedSolidFaceLabel;
    const int preSelHostFeatId = m_preselectedHostFeatureId;
    const auto preSelFaceRef = m_preselectedFaceRef;
    capturePlanesVisibleIn3D();

    if (m_deps.cancelActiveToolsCallback) m_deps.cancelActiveToolsCallback();
    if (m_deps.vtkWidget && m_deps.vtkWidget->isSegmentModeEnabled()) m_deps.vtkWidget->setSegmentModeEnabled(false);
    if (m_currentSketch) onCloseSketch();

    if (preSelPlaneId != 0 && m_deps.partDocument) {
        if (const auto* refPlane = m_deps.partDocument->referencePlane(preSelPlaneId)) {
            if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->clearSelection();
            clearPreselectedSolidFacePlane();
            createSketchOnPlane(refPlane->plane, refPlane->name, refPlane->id);
            return;
        }
    }
    if (preSelFace.has_value() && m_deps.partDocument) {
        clearPreselectedSolidFacePlane();
        createSketchOnPlane(*preSelFace, preSelFaceLabel.isEmpty() ? tr("Solid Face") : preSelFaceLabel,
                            0, preSelHostFeatId, preSelFaceRef);
        return;
    }

    m_pendingPlaneSelection = true;
    if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->enterSelectionMode();
    if (m_deps.vtkWidget) m_deps.vtkWidget->setFaceSelectionModeEnabled(true);
    emit pendingPlaneSelectionChanged(true);
    emit statusMessage(tr("Select a plane or face (click in 3D view, Scene Browser, or Feature Tree)"));
}

void SketchSessionController::onPlaneSelected(int planeId)
{
    if (!m_pendingPlaneSelection || !m_deps.partDocument) return;
    finishPlaneSelectionUi();
    const TubeCAD::Model::ReferencePlane* refPlane = m_deps.partDocument->referencePlane(planeId);
    if (!refPlane) { QMessageBox::warning(m_deps.parentWidget, tr("Error"), tr("Invalid plane selected")); return; }
    createSketchOnPlane(refPlane->plane, refPlane->name, refPlane->id);
}

void SketchSessionController::onPlaneDoubleClicked(int planeId)
{
    if (!m_deps.partDocument) return;
    capturePlanesVisibleIn3D();
    if (m_pendingPlaneSelection) finishPlaneSelectionUi();
    if (m_deps.cancelActiveToolsCallback) m_deps.cancelActiveToolsCallback();
    if (m_currentSketch) onCloseSketch();
    if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->clearSelection();
    const TubeCAD::Model::ReferencePlane* refPlane = m_deps.partDocument->referencePlane(planeId);
    if (!refPlane) { QMessageBox::warning(m_deps.parentWidget, tr("Error"), tr("Invalid plane selected")); return; }
    createSketchOnPlane(refPlane->plane, refPlane->name, refPlane->id);
}

void SketchSessionController::onNormalToPlane(int planeId) {
    if (receivers(SIGNAL(normalToPlaneDelegated(int))) > 0) { emit normalToPlaneDelegated(planeId); return; }
    if (!m_deps.partDocument || !m_deps.vtkWidget) return;
    const TubeCAD::Model::ReferencePlane* refPlane = m_deps.partDocument->referencePlane(planeId);
    if (!refPlane) return;
    const auto& pl = refPlane->plane;
    m_deps.vtkWidget->orientCameraToPlane(pl.normal().x(), pl.normal().y(), pl.normal().z(), pl.origin().x(), pl.origin().y(), pl.origin().z());
    emit statusMessage(tr("Camera aligned Normal To %1 (Ctrl+8)").arg(refPlane->name));
}

void SketchSessionController::onNormalToActiveOrSelected() {
    if (!m_deps.vtkWidget) return;
    if (m_currentSketch) {
        const auto& pl = m_currentSketch->plane();
        m_deps.vtkWidget->orientCameraToPlane(pl.normal().x(), pl.normal().y(), pl.normal().z(), pl.origin().x(), pl.origin().y(), pl.origin().z());
        emit statusMessage(tr("Camera aligned Normal To %1 (Ctrl+8)").arg(m_currentSketch->name()));
        return;
    }
    if (m_deps.referencePlaneVisualizer && m_deps.referencePlaneVisualizer->selectedPlaneId() != 0) {
        onNormalToPlane(m_deps.referencePlaneVisualizer->selectedPlaneId());
    } else if (m_preselectedSolidFacePlane.has_value()) {
        const auto& pl = *m_preselectedSolidFacePlane;
        m_deps.vtkWidget->orientCameraToPlane(pl.normal().x(), pl.normal().y(), pl.normal().z(), pl.origin().x(), pl.origin().y(), pl.origin().z());
        emit statusMessage(tr("Camera aligned Normal To %1 (Ctrl+8)").arg(m_preselectedSolidFaceLabel.isEmpty() ? tr("Solid Face") : m_preselectedSolidFaceLabel));
    } else {
        emit statusMessage(tr("Ctrl+8 Normal To: select a Reference Plane or Solid Face, or enter a 2D Sketch first"));
    }
}

void SketchSessionController::enterSketchSessionUi(
    TubeCAD::Model::Sketch* sketch, const QString& statusText)
{
    m_currentSketch = sketch;
    if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->showOnlyActiveSketchPlane(sketch->plane(), statusText);
    emit sketchModeEntered();
    if (m_deps.sketchToolbar) {
        if (!sketch->conflictingConstraintIds().empty()) m_deps.sketchToolbar->updateConflictDiagnostics(sketch->conflictingConstraintIds());
        else m_deps.sketchToolbar->updateDOF(sketch->degreesOfFreedom());
    }

    emit statusMessage(statusText);
    if (m_documentSketchesOverlay) m_documentSketchesOverlay->setEditingSketchId(sketch->id());
    if (m_deps.sketchVisualizer) { m_deps.sketchVisualizer->setSketch(m_currentSketch); m_deps.sketchVisualizer->setVisible(true); }
    if (m_deps.sketchFabController) m_deps.sketchFabController->onSketchEntered(sketch->id());
    if (m_deps.sketchInteractorStyle) {
        m_deps.sketchInteractorStyle->SetSketch(m_currentSketch);
        m_deps.sketchInteractorStyle->SetTool(SketchTool::None);
    }
    if (m_deps.vtkWidget) {
        m_deps.vtkWidget->setCustomInteractorStyle(m_deps.sketchInteractorStyle);
        const auto plane = sketch->plane();
        const auto n = plane.normal().normalized();
        auto x = plane.xAxis();
        x = (x - n * x.dot(n));
        if (x.length() < 1e-6) x = ((std::abs(n.x()) < 0.9) ? TubeCAD::Geometry::Vector3::unitX() : TubeCAD::Geometry::Vector3::unitY()) - n * ((std::abs(n.x()) < 0.9) ? n.x() : n.y());
        const auto localY = n.cross(x.normalized()).normalized();
        if (vtkRenderer* ren = m_deps.vtkWidget->getRenderer(); ren && ren->GetActiveCamera()) {
            vtkCamera* cam = ren->GetActiveCamera();
            const double dist = std::max(120.0, cam->GetDistance());
            const auto o = plane.origin();
            cam->SetFocalPoint(o.x(), o.y(), o.z());
            cam->SetPosition(o.x() + n.x() * dist, o.y() + n.y() * dist, o.z() + n.z() * dist);
            cam->SetViewUp(localY.x(), localY.y(), localY.z());
            ren->ResetCameraClippingRange();
            if (m_deps.vtkWidget->renderWindow()) m_deps.vtkWidget->renderWindow()->Render();
        } else {
            m_deps.vtkWidget->orientCameraToPlane(plane.normal().x(), plane.normal().y(), plane.normal().z(),
                                                  plane.origin().x(), plane.origin().y(), plane.origin().z());
        }
    }
}

void SketchSessionController::createSketchOnPlane(
    const TubeCAD::Geometry::Plane& plane, const QString& planeName,
    int refPlaneId, int hostFeatureId, const TubeCAD::Model::TopoRef& faceRef)
{
    if (!m_deps.partDocument) return;
    TubeCAD::Model::Sketch* sketch = m_deps.partDocument->addSketch(plane);
    if (!sketch) { QMessageBox::warning(m_deps.parentWidget, tr("Error"), tr("Failed to create sketch")); return; }
    if (refPlaneId != 0) {
        m_deps.partDocument->attachSketchToReferencePlane(sketch->id(), refPlaneId, false);
    } else if (hostFeatureId >= 0 && faceRef.isValidRef()) {
        m_deps.partDocument->attachSketchToSolidFace(sketch->id(), hostFeatureId, faceRef, false);
    }

    m_createdNewInSession = true;
    m_editStartSnapshot = TubeCAD::App::captureSketchSnapshot(*sketch);
    if (m_deps.featureTreeWidget) m_deps.featureTreeWidget->addSketch(sketch);
    if (m_deps.fusionShell) m_deps.fusionShell->recordSketchAdded(sketch->id(), sketch->name());
    enterSketchSessionUi(sketch, QStringLiteral("Editing %1 on %2").arg(sketch->name(), planeName));
}

namespace {
TubeCAD::Geometry::Plane pickedFaceToCenteredPlane(const VTKViewerWidget::PickedFaceInfo& faceInfo)
{
    gp_Pnt origin = faceInfo.plane.Location();
    const gp_Dir normal = faceInfo.plane.Axis().Direction();
    if (!faceInfo.face.IsNull()) {
        GProp_GProps props;
        BRepGProp::SurfaceProperties(faceInfo.face, props);
        const gp_Pnt c = props.CentreOfMass();
        const double dist = (c.X() - origin.X()) * normal.X() + (c.Y() - origin.Y()) * normal.Y() + (c.Z() - origin.Z()) * normal.Z();
        origin = gp_Pnt(c.X() - dist * normal.X(), c.Y() - dist * normal.Y(), c.Z() - dist * normal.Z());
    }
    const gp_Dir xDir = gp_Pln(origin, normal).XAxis().Direction();
    return TubeCAD::Geometry::Plane({origin.X(), origin.Y(), origin.Z()}, {normal.X(), normal.Y(), normal.Z()}, {xDir.X(), xDir.Y(), xDir.Z()});
}

void resolvePickedFaceHostRef(TubeCAD::Model::PartDocument* doc, const VTKViewerWidget::PickedFaceInfo& fi,
                              int& outFeatId, TubeCAD::Model::TopoRef& outRef)
{
    outFeatId = -1; outRef = {};
    if (!doc || fi.face.IsNull()) return;
    for (const auto& b : doc->bodyRegistry().activeBodies()) {
        if (b.shape.IsNull()) continue;
        for (TopExp_Explorer exp(b.shape, TopAbs_FACE); exp.More(); exp.Next()) {
            if (exp.Current().IsSame(fi.face)) {
                outFeatId = b.sourceFeatureId;
                const auto* hf = doc->feature(b.sourceFeatureId);
                const TopoDS_Shape& ownerShape = (hf && hf->hasShape()) ? hf->shape() : b.shape;
                outRef = TubeCAD::Model::TopoRefResolver::captureFaceRef(
                    b.bodyId, b.sourceFeatureId, TubeCAD::Model::TopoRole::GenericFace, -1,
                    TopoDS::Face(exp.Current()), ownerShape, hf ? hf->shapeHistory() : nullptr);
                return;
            }
        }
    }
}
} // namespace

void SketchSessionController::onFaceSelected(int screenX, int screenY)
{
    if (!m_pendingPlaneSelection || !m_deps.vtkWidget) return;
    const auto faceInfo = m_deps.vtkWidget->pickFaceAtScreenPos(screenX, screenY);
    if (!faceInfo.isValid) return;
    if (!faceInfo.isPlanar) {
        QMessageBox::information(m_deps.parentWidget, tr("Cannot Sketch"), tr("Cannot create sketch on curved surface. Please select a flat face."));
        return;
    }
    int hostFeatId = -1; TubeCAD::Model::TopoRef faceRef;
    resolvePickedFaceHostRef(m_deps.partDocument, faceInfo, hostFeatId, faceRef);
    finishPlaneSelectionUi();
    clearPreselectedSolidFacePlane();
    createSketchOnPlane(pickedFaceToCenteredPlane(faceInfo), tr("Solid Face"), 0, hostFeatId, faceRef);
}

void SketchSessionController::onSketchSolidFaceDirect(int vtkScreenX, int vtkScreenY)
{
    if (!m_deps.vtkWidget) return;
    const auto faceInfo = m_deps.vtkWidget->pickFaceAtScreenPos(vtkScreenX, vtkScreenY);
    if (!faceInfo.isValid || !faceInfo.isPlanar) return;
    int hostFeatId = -1; TubeCAD::Model::TopoRef faceRef;
    resolvePickedFaceHostRef(m_deps.partDocument, faceInfo, hostFeatId, faceRef);
    createSketchOnSolidFacePlane(pickedFaceToCenteredPlane(faceInfo), tr("Solid Face"), hostFeatId, faceRef);
}

void SketchSessionController::onNormalToSolidFace(int vtkScreenX, int vtkScreenY) {
    if (receivers(SIGNAL(normalToSolidFaceDelegated(int,int))) > 0) { emit normalToSolidFaceDelegated(vtkScreenX, vtkScreenY); return; }
    if (!m_deps.vtkWidget) return;
    const auto faceInfo = m_deps.vtkWidget->pickFaceAtScreenPos(vtkScreenX, vtkScreenY);
    if (!faceInfo.isValid || !faceInfo.isPlanar) return;
    const gp_Pnt o = faceInfo.plane.Location(); const gp_Dir n = faceInfo.plane.Axis().Direction();
    m_deps.vtkWidget->orientCameraToPlane(n.X(), n.Y(), n.Z(), o.X(), o.Y(), o.Z());
    emit statusMessage(tr("Camera aligned Normal To Solid Face"));
}

void SketchSessionController::onCloseSketch() {
    bool sketchWasDirty = false; int sketchId = -1;
    if (m_currentSketch) {
        sketchWasDirty = m_currentSketch->isDirty(); sketchId = m_currentSketch->id();
        m_currentSketch->solve();
        if (m_deps.sketchFabController) m_deps.sketchFabController->onSketchExited();
        if (m_deps.sketchInteractorStyle) { m_deps.sketchInteractorStyle->CancelOperation(); m_deps.sketchInteractorStyle->SetSketch(nullptr); }
        if (m_deps.sketchVisualizer) { m_deps.sketchVisualizer->setVisible(false); m_deps.sketchVisualizer->setSketch(nullptr); }
        if (m_deps.vtkWidget) m_deps.vtkWidget->restoreDefaultInteractorStyle();
        m_currentSketch = nullptr;
        if (m_documentSketchesOverlay) m_documentSketchesOverlay->setEditingSketchId(-1);
    }
    emit sketchModeExited();
    if (sketchWasDirty && sketchId >= 0 && m_deps.partDocument) {
        m_deps.partDocument->markDirty(sketchId); m_deps.partDocument->recompute(); updateFeatureVisualization();
    }
    if (m_deps.vtkWidget) m_deps.vtkWidget->setFeatureShapeVisible(true);
    if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->restoreFromSketchContext(m_planesVisibleIn3D);
    emit statusMessage(tr("Sketch closed"));
}

void SketchSessionController::onCancelAndDiscardSketch()
{
    if (!m_currentSketch) return;
    TubeCAD::Model::Sketch* sk = m_currentSketch;
    const int sketchId = sk->id();
    const bool wasBrandNew = m_createdNewInSession;
    if (m_deps.sketchFabController) m_deps.sketchFabController->onSketchExited();
    if (m_deps.sketchInteractorStyle) { m_deps.sketchInteractorStyle->CancelOperation(); m_deps.sketchInteractorStyle->SetSketch(nullptr); }
    if (m_deps.sketchVisualizer) { m_deps.sketchVisualizer->setVisible(false); m_deps.sketchVisualizer->setSketch(nullptr); }
    if (m_deps.vtkWidget) m_deps.vtkWidget->restoreDefaultInteractorStyle();
    m_currentSketch = nullptr; m_createdNewInSession = false;
    if (wasBrandNew && m_deps.partDocument && !m_deps.partDocument->isSketchUsedByFeature(sk)) {
        if (m_deps.featureTreeWidget) m_deps.featureTreeWidget->removeSketch(sk);
        if (m_deps.fusionShell) m_deps.fusionShell->recordSketchRemoved(sketchId);
        m_deps.partDocument->removeSketch(sk);
    } else {
        TubeCAD::App::restoreSketchSnapshot(*sk, m_editStartSnapshot); sk->solve(); sk->setDirty(false);
    }
    emit sketchModeExited();
    if (m_documentSketchesOverlay) { m_documentSketchesOverlay->setEditingSketchId(-1); m_documentSketchesOverlay->updateAll(); }
    if (m_deps.vtkWidget) m_deps.vtkWidget->setFeatureShapeVisible(true);
    if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->restoreFromSketchContext(m_planesVisibleIn3D);
    emit statusMessage(tr("Sketch changes discarded"));
}

void SketchSessionController::onEditSketch(TubeCAD::Model::Sketch* sketch)
{
    if (!sketch || m_currentSketch == sketch) return;
    capturePlanesVisibleIn3D();
    if (m_deps.cancelActiveToolsCallback) m_deps.cancelActiveToolsCallback();
    if (m_currentSketch) onCloseSketch();
    m_createdNewInSession = false;
    m_editStartSnapshot = TubeCAD::App::captureSketchSnapshot(*sketch);
    enterSketchSessionUi(sketch, QStringLiteral("Editing %1").arg(sketch->name()));
    if (m_deps.vtkWidget) m_deps.vtkWidget->setFeatureShapeVisible(false);
}

void SketchSessionController::onDeleteSketchRequested(TubeCAD::Model::Sketch* sketch)
{
    if (!sketch || !m_deps.partDocument) return;
    const int sketchId = sketch->id();
    const QString sketchName = sketch->name();
    if (m_deps.partDocument->isSketchUsedByFeature(sketch)) {
        QMessageBox::warning(m_deps.parentWidget, tr("Cannot Delete Sketch"),
            tr("Sketch '%1' is used by a feature.\nDelete the dependent feature first.").arg(sketchName));
        return;
    }
    const QPointer<SketchSessionController> self(this);
    if (QMessageBox::question(m_deps.parentWidget, tr("Delete Sketch"),
            tr("Are you sure you want to delete sketch '%1'?\nThis action cannot be undone.").arg(sketchName),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    if (!self || !m_deps.partDocument) return;
    auto* liveSketch = m_deps.partDocument->sketch(sketchId);
    if (!liveSketch || m_deps.partDocument->isSketchUsedByFeature(liveSketch)) return;
    if (m_currentSketch == liveSketch) {
        if (m_deps.sketchFabController) m_deps.sketchFabController->onSketchExited();
        if (m_deps.sketchInteractorStyle) { m_deps.sketchInteractorStyle->CancelOperation(); m_deps.sketchInteractorStyle->SetSketch(nullptr); }
        if (m_deps.sketchVisualizer) { m_deps.sketchVisualizer->setVisible(false); m_deps.sketchVisualizer->setSketch(nullptr); }
        if (m_deps.vtkWidget) m_deps.vtkWidget->restoreDefaultInteractorStyle();
        m_currentSketch = nullptr; emit sketchModeExited();
        if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->restoreFromSketchContext(m_planesVisibleIn3D);
        if (!self || !m_deps.partDocument) return;
        liveSketch = m_deps.partDocument->sketch(sketchId);
        if (!liveSketch || m_deps.partDocument->isSketchUsedByFeature(liveSketch)) return;
    }
    if (!m_deps.partDocument->removeSketch(liveSketch)) return;
    if (m_deps.featureTreeWidget) m_deps.featureTreeWidget->removeSketch(liveSketch);
    if (m_deps.fusionShell) m_deps.fusionShell->recordSketchRemoved(sketchId);
    emit statusMessage(tr("Sketch deleted"));
}

void SketchSessionController::activateDrawingTool(int toolCode, const QString& prompt)
{
    if (!m_deps.sketchInteractorStyle || !m_currentSketch) { emit statusMessage(tr("Error: No active sketch")); return; }
    m_deps.sketchInteractorStyle->SetTool(static_cast<SketchTool>(toolCode));
    emit statusMessage(prompt);
}

void SketchSessionController::onSketchLineTool() { activateDrawingTool(static_cast<int>(SketchTool::Line), tr("Line tool: Click start and endpoints. Right-click to finish.")); }
void SketchSessionController::onSketchCircleTool() { activateDrawingTool(static_cast<int>(SketchTool::Circle), tr("Circle tool: Click center, then click to set radius.")); }
void SketchSessionController::onSketchRectangleTool() { activateDrawingTool(static_cast<int>(SketchTool::Rectangle), tr("Rectangle tool: Click first corner, then opposite corner.")); }
void SketchSessionController::onSketchArcTool() { activateDrawingTool(static_cast<int>(SketchTool::Arc), tr("Arc tool: Click center, then start point, then end point.")); }
void SketchSessionController::onSketchTrimTool() { activateDrawingTool(static_cast<int>(SketchTool::Trim), tr("Trim tool: Click on a line segment to remove it.")); }
void SketchSessionController::onSketchOffsetTool() {
    if (m_deps.sketchFabController && m_currentSketch) { m_deps.sketchFabController->activateTool(QStringLiteral("sketch.offset")); return; }
    activateDrawingTool(static_cast<int>(SketchTool::Offset), tr("Offset tool: Select an entity and drag to create offset."));
}
void SketchSessionController::onSketchSmartDimensionTool() { activateDrawingTool(static_cast<int>(SketchTool::SmartDimension), tr("Smart Dimension: Click entity or two entities for distance/angle.")); }

void SketchSessionController::updateFeatureVisualization()
{
    if (!m_deps.partDocument || !m_deps.vtkWidget) return;
    const TopoDS_Shape& shape = m_deps.partDocument->shape();
    if (!shape.IsNull()) { m_deps.vtkWidget->setPartDocumentShape(shape); emit statusMessage(tr("Feature shape updated")); }
}
#else
void SketchSessionController::handleSketchEscape() {} void SketchSessionController::onNewSketch() {} void SketchSessionController::onPlaneSelected(int) {}
void SketchSessionController::onPlaneDoubleClicked(int) {} void SketchSessionController::onNormalToPlane(int) {} void SketchSessionController::onNormalToActiveOrSelected() {}
void SketchSessionController::onFaceSelected(int, int) {} void SketchSessionController::onSketchSolidFaceDirect(int, int) {} void SketchSessionController::onNormalToSolidFace(int, int) {}
void SketchSessionController::onCloseSketch() {} void SketchSessionController::onCancelAndDiscardSketch() {} void SketchSessionController::onEditSketch(TubeCAD::Model::Sketch*) {}
void SketchSessionController::onDeleteSketchRequested(TubeCAD::Model::Sketch*) {} void SketchSessionController::onSketchLineTool() {} void SketchSessionController::onSketchCircleTool() {}
void SketchSessionController::onSketchRectangleTool() {} void SketchSessionController::onSketchArcTool() {} void SketchSessionController::onSketchTrimTool() {}
void SketchSessionController::onSketchOffsetTool() {} void SketchSessionController::onSketchSmartDimensionTool() {} void SketchSessionController::updateFeatureVisualization() {}
#endif
