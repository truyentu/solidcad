// src/app/ViewAndShortcutController.cpp
#include "ViewAndShortcutController.h"

#include "FusionShellController.h"
#include "MainWindow.h"
#include "SketchSessionController.h"
#include "ui/FeatureTreeWidget.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TubeCAD/UI/Widgets/SolidWorksHudWidgets.h>

#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QShortcut>
#include <QTextEdit>

#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <vtkCallbackCommand.h>
#include <vtkCamera.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

namespace {
bool isEditableTextWidget(QWidget* w)
{
    if (!w) return false;
    if (qobject_cast<QLineEdit*>(w) || qobject_cast<QAbstractSpinBox*>(w) ||
        qobject_cast<QTextEdit*>(w) || qobject_cast<QPlainTextEdit*>(w)) {
        return true;
    }
    if (auto* cb = qobject_cast<QComboBox*>(w)) return cb->isEditable();
    return false;
}
} // namespace

ViewAndShortcutController::ViewAndShortcutController(
    MainWindow* mainWindow, VTKViewerWidget* vtkWidget, FusionShellController* fusionShell,
    TubeCAD::Model::PartDocument* partDocument, FeatureTreeWidget* featureTree,
    SketchSessionController* sketchSession, ReferencePlaneVisualizer* refPlaneVis, QObject* parent)
    : QObject(parent), m_mainWindow(mainWindow), m_vtkWidget(vtkWidget)
    , m_fusionShell(fusionShell), m_partDocument(partDocument)
    , m_featureTree(featureTree), m_sketchSession(sketchSession), m_refPlaneVis(refPlaneVis)
{
    if (!m_vtkWidget) return;
    m_vtkWidget->setCameraOrientationWidgetVisible(false);

    m_viewCube = new TubeCAD::UI::ViewCubeOverlayWidget(m_vtkWidget);
    m_viewCube->move(12, 52);
    m_viewCube->show();

    m_breadcrumbBar = new TubeCAD::UI::SelectionBreadcrumbBar(m_vtkWidget);
    m_spaceOverlay = new TubeCAD::UI::SpacebarOrientationOverlay(m_vtkWidget);
    m_shortcutPopup = new TubeCAD::UI::ShortcutBarPopup(m_vtkWidget);
    m_confirmPill = new TubeCAD::UI::PointerConfirmPill(m_vtkWidget);
    m_confirmCorner = new TubeCAD::UI::ConfirmationCornerWidget(m_vtkWidget);

    connect(m_viewCube, &TubeCAD::UI::ViewCubeOverlayWidget::viewSelected, this, &ViewAndShortcutController::applyViewById);
    connect(m_viewCube, &TubeCAD::UI::ViewCubeOverlayWidget::roll90Requested, this, &ViewAndShortcutController::rollCamera90);
    connect(m_viewCube, &TubeCAD::UI::ViewCubeOverlayWidget::normalToRequested, this, &ViewAndShortcutController::triggerNormalTo);
    connect(m_viewCube, &TubeCAD::UI::ViewCubeOverlayWidget::spacebarPaletteRequested, this, &ViewAndShortcutController::toggleSpacebarPalette);

    connect(m_spaceOverlay, &TubeCAD::UI::SpacebarOrientationOverlay::standardViewPicked, this, [this](const QString& vid) {
        applyViewById(vid);
        if (!m_spaceOverlay->isPinned()) m_spaceOverlay->hide();
    });
    connect(m_spaceOverlay, &TubeCAD::UI::SpacebarOrientationOverlay::axonometricModeChanged, this, [this](TubeCAD::Model::AxonometricMode m) {
        m_axoMode = m;
        saveSettings();
    });
    connect(m_spaceOverlay, &TubeCAD::UI::SpacebarOrientationOverlay::normalToClicked, this, [this]() {
        triggerNormalTo();
        if (!m_spaceOverlay->isPinned()) m_spaceOverlay->hide();
    });
    connect(m_spaceOverlay, &TubeCAD::UI::SpacebarOrientationOverlay::prevViewClicked, this, &ViewAndShortcutController::restorePreviousView);
    connect(m_spaceOverlay, &TubeCAD::UI::SpacebarOrientationOverlay::saveNamedViewRequested, this, &ViewAndShortcutController::saveNamedView);
    connect(m_spaceOverlay, &TubeCAD::UI::SpacebarOrientationOverlay::savedViewClicked, this, [this](int idx) {
        if (idx >= 0 && idx < static_cast<int>(m_savedViews.size())) {
            TubeCAD::Model::StandardViewSpec p{QStringLiteral("saved"), m_savedViews[size_t(idx)].name,
                                               m_savedViews[size_t(idx)].eyeDir, m_savedViews[size_t(idx)].viewUp};
            applyCameraPose(p, true);
        }
    });
    connect(m_spaceOverlay, &TubeCAD::UI::SpacebarOrientationOverlay::closeRequested, m_spaceOverlay, &QWidget::hide);

    connect(m_shortcutPopup, &TubeCAD::UI::ShortcutBarPopup::commandTriggered, this, [this](const QString& cmdId) {
        if (m_fusionShell) m_fusionShell->triggerCommand(cmdId);
    });
    connect(m_shortcutPopup, &TubeCAD::UI::ShortcutBarPopup::pinCommandRequested, this, [this](const QString& cmdId) {
        QStringList& pins = m_pinnedByMode[m_lastShortcutModeKey];
        pins.removeAll(cmdId);
        pins.prepend(cmdId);
        while (pins.size() > 12) pins.removeLast();
        saveSettings();
        if (m_shortcutPopup) {
            m_shortcutPopup->prependModeShortcut({cmdId, cmdId.section(QLatin1Char('.'), 1), QString(), QString()});
        }
        emit statusMessage(tr("Pinned '%1' to [S] Shortcut Bar (%2)").arg(cmdId, m_lastShortcutModeKey));
    });

    connect(m_confirmPill, &TubeCAD::UI::PointerConfirmPill::confirmClicked, this, &ViewAndShortcutController::handleConfirmAction);
    connect(m_confirmPill, &TubeCAD::UI::PointerConfirmPill::cancelClicked, this, &ViewAndShortcutController::handleCancelAction);
    connect(m_confirmCorner, &TubeCAD::UI::ConfirmationCornerWidget::confirmClicked, this, &ViewAndShortcutController::handleConfirmAction);
    connect(m_confirmCorner, &TubeCAD::UI::ConfirmationCornerWidget::cancelClicked, this, &ViewAndShortcutController::handleCancelAction);

    connect(m_breadcrumbBar, &TubeCAD::UI::SelectionBreadcrumbBar::breadcrumbActivated, this, [this](const QString& kind, int id) {
        if (kind == QLatin1String("feature") || kind == QLatin1String("body")) emit editFeatureRequestedFromBreadcrumb(id);
        else if (kind == QLatin1String("sketch") && m_partDocument && m_sketchSession) {
            if (auto* sk = m_partDocument->sketch(id)) m_sketchSession->onEditSketch(sk);
        } else if (kind == QLatin1String("plane")) {
            emit breadcrumbPlaneActivated(id);
            triggerNormalToPlane(id);
        }
    });

    if (m_fusionShell) {
        connect(m_fusionShell, &FusionShellController::themeDisplayUpdated, this, [this](const QString& name) {
            setDarkTheme(name.contains(QLatin1String("Dark"), Qt::CaseInsensitive));
        });
        if (auto* hud = m_fusionShell->viewportHud()) {
            connect(hud, &TubeCAD::UI::ViewportHudOverlay::orientPaletteRequested, this, &ViewAndShortcutController::toggleSpacebarPalette);
            connect(hud, &TubeCAD::UI::ViewportHudOverlay::normalToRequested, this, &ViewAndShortcutController::triggerNormalTo);
        }
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            card->installEventFilter(this);
            connect(card, &TubeCAD::UI::FloatingCommandCard::collapsedChanged,
                    this, &ViewAndShortcutController::syncConfirmationCorner);
        }
    }
    if (m_featureTree) {
        connect(m_featureTree, &FeatureTreeWidget::planeSelected, this, &ViewAndShortcutController::setSelectedPlaneId);
        connect(m_featureTree, &FeatureTreeWidget::sketchSelected, this, [this](TubeCAD::Model::Sketch* sk) {
            if (sk) updateBreadcrumbsForSketch(sk->id());
        });
        connect(m_featureTree, &FeatureTreeWidget::featureSelected, this, [this](TubeCAD::Model::IFeature* f) {
            if (f) updateBreadcrumbsForFeature(f->id());
        });
    }
    if (m_sketchSession) {
        connect(m_sketchSession, &SketchSessionController::normalToPlaneDelegated,
                this, &ViewAndShortcutController::triggerNormalToPlane);
        connect(m_sketchSession, &SketchSessionController::normalToSolidFaceDelegated,
                this, &ViewAndShortcutController::triggerNormalToSolidFace);
        connect(m_sketchSession, &SketchSessionController::sketchModeEntered, this, [this]() {
            if (m_sketchSession && m_sketchSession->currentSketch()) {
                auto* sk = m_sketchSession->currentSketch();
                m_normalFlipState.lastTargetKey = QStringLiteral("sketch_%1").arg(sk->id());
                m_normalFlipState.flipSign = 1;
                m_normalFlipState.lastEyeDir = sk->plane().normal().normalized();
            } else {
                m_normalFlipState.flipSign = 1;
            }
            if (m_viewCube) m_viewCube->setNormalFlipSign(1);
            clearBreadcrumbs();
            syncConfirmationCorner();
        });
        connect(m_sketchSession, &SketchSessionController::sketchModeExited, this, [this]() {
            if (m_confirmPill) m_confirmPill->hide();
            syncConfirmationCorner();
        });
    }

    if (m_mainWindow) {
        const struct { const char* seq; const char* vid; } kCtrlViews[] = {
            {"Ctrl+1","front"}, {"Ctrl+2","back"}, {"Ctrl+3","left"},
            {"Ctrl+4","right"}, {"Ctrl+5","top"},  {"Ctrl+6","bottom"}, {"Ctrl+7","iso"}
        };
        for (const auto& kv : kCtrlViews) {
            connect(new QShortcut(QKeySequence(QString::fromLatin1(kv.seq)), m_mainWindow), &QShortcut::activated,
                    this, [this, id = QString::fromLatin1(kv.vid)]() { applyViewById(id); });
        }
        connect(new QShortcut(QKeySequence(QStringLiteral("Ctrl+8")), m_mainWindow), &QShortcut::activated,
                this, &ViewAndShortcutController::triggerNormalTo);
    }

    if (vtkRenderer* ren = m_vtkWidget->getRenderer(); ren && ren->GetActiveCamera()) {
        m_camObserver = vtkSmartPointer<vtkCallbackCommand>::New();
        m_camObserver->SetClientData(this);
        m_camObserver->SetCallback([](vtkObject*, unsigned long, void* client, void*) {
            if (auto* self = static_cast<ViewAndShortcutController*>(client)) self->syncCameraToViewCube();
        });
        ren->GetActiveCamera()->AddObserver(vtkCommand::ModifiedEvent, m_camObserver);
    }

    m_vtkWidget->installEventFilter(this);
    qApp->installEventFilter(this);
    loadSettings();
    syncCameraToViewCube();
    syncConfirmationCorner();
}

ViewAndShortcutController::~ViewAndShortcutController()
{
    qApp->removeEventFilter(this);
    if (m_vtkWidget && m_vtkWidget->getRenderer() && m_vtkWidget->getRenderer()->GetActiveCamera() && m_camObserver) {
        m_vtkWidget->getRenderer()->GetActiveCamera()->RemoveObserver(m_camObserver);
    }
}

bool ViewAndShortcutController::eventFilter(QObject* watched, QEvent* event)
{
    if (!event) return QObject::eventFilter(watched, event);

    if (watched == m_vtkWidget && (event->type() == QEvent::Resize || event->type() == QEvent::Show)) {
        repositionOverlays();
    } else if (m_fusionShell && watched == m_fusionShell->floatingCommandCard() &&
               (event->type() == QEvent::Show || event->type() == QEvent::Hide ||
                event->type() == QEvent::LayoutRequest || event->type() == QEvent::Paint)) {
        syncConfirmationCorner();
    }

    if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        const QPoint gpos = me->globalPosition().toPoint();
        if (m_shortcutPopup && m_shortcutPopup->isVisible() &&
            !m_shortcutPopup->rect().contains(m_shortcutPopup->mapFromGlobal(gpos))) {
            m_shortcutPopup->hide();
        }
        if (m_confirmPill && m_confirmPill->isVisible() &&
            !m_confirmPill->rect().contains(m_confirmPill->mapFromGlobal(gpos))) {
            m_confirmPill->hide();
        }
        if (m_spaceOverlay && m_spaceOverlay->isVisible() && !m_spaceOverlay->isPinned() && m_vtkWidget &&
            !m_vtkWidget->rect().contains(m_vtkWidget->mapFromGlobal(gpos))) {
            m_spaceOverlay->hide();
        }
    }

    if ((event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress) &&
        m_mainWindow && m_mainWindow->isActiveWindow() &&
        QApplication::activePopupWidget() == nullptr && QApplication::activeModalWidget() == nullptr) {
        auto* ke = static_cast<QKeyEvent*>(event);

        if (ke->key() == Qt::Key_Escape) {
            const bool anyPopupVisible =
                (m_shortcutPopup && m_shortcutPopup->isVisible()) ||
                (m_spaceOverlay && m_spaceOverlay->isVisible()) ||
                (m_confirmPill && m_confirmPill->isVisible());
            if (anyPopupVisible) {
                if (event->type() == QEvent::ShortcutOverride) { event->accept(); return true; }
                if (m_shortcutPopup && m_shortcutPopup->isVisible()) m_shortcutPopup->hide();
                else if (m_spaceOverlay && m_spaceOverlay->isVisible()) m_spaceOverlay->hide();
                else if (m_confirmPill && m_confirmPill->isVisible()) m_confirmPill->hide();
                if (m_vtkWidget) m_vtkWidget->setFocus();
                return true;
            }
            QWidget* fw = QApplication::focusWidget();
            if (isEditableTextWidget(fw)) {
                if (event->type() == QEvent::ShortcutOverride) { event->accept(); return true; }
                fw->clearFocus();
                if (m_vtkWidget) m_vtkWidget->setFocus();
                m_mainWindow->onEscapePressed();
                return true;
            }
            return false;
        }

        if (ke->isAutoRepeat() || isEditableTextWidget(QApplication::focusWidget())) return false;

        const bool plain = (ke->modifiers() == Qt::NoModifier);
        const bool spaceOk = plain || (ke->modifiers() == Qt::ControlModifier);
        if ((spaceOk && ke->key() == Qt::Key_Space) ||
            (plain && (ke->key() == Qt::Key_S || ke->key() == Qt::Key_D))) {
            if (event->type() == QEvent::ShortcutOverride) { event->accept(); return true; }
            if (ke->key() == Qt::Key_Space) toggleSpacebarPalette();
            else if (ke->key() == Qt::Key_S) triggerSKeyShortcutBar();
            else if (ke->key() == Qt::Key_D) triggerDKeyConfirmOrBreadcrumb();
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

void ViewAndShortcutController::setModernShellMode(bool enabled)
{
    m_modernShellMode = enabled;
    if (m_viewCube) m_viewCube->setCompactTriadMode(enabled);
    repositionOverlays();
    syncConfirmationCorner();
}

void ViewAndShortcutController::setDarkTheme(bool dark)
{
    if (m_viewCube) m_viewCube->setDarkTheme(dark);
    if (m_breadcrumbBar) m_breadcrumbBar->setDarkTheme(dark);
    if (m_shortcutPopup) m_shortcutPopup->setDarkTheme(dark);
    if (m_confirmPill) m_confirmPill->setDarkTheme(dark);
    if (m_confirmCorner) m_confirmCorner->setDarkTheme(dark);
}

void ViewAndShortcutController::repositionOverlays()
{
    if (!m_vtkWidget) return;
    if (m_viewCube) {
        if (m_viewCube->isCompactTriadMode()) {
            m_viewCube->move(12, std::max(12, m_vtkWidget->height() - m_viewCube->height() - 12));
        } else {
            m_viewCube->move(12, 52);
        }
        m_viewCube->raise();
    }
    if (m_spaceOverlay) m_spaceOverlay->setGeometry(m_vtkWidget->rect());
    if (m_confirmCorner) m_confirmCorner->repositionInViewport(m_vtkWidget->rect());
}

void ViewAndShortcutController::syncCameraToViewCube()
{
    if (!m_vtkWidget || !m_viewCube || !m_vtkWidget->getRenderer()) return;
    vtkCamera* cam = m_vtkWidget->getRenderer()->GetActiveCamera();
    if (!cam) return;
    double pos[3], fp[3], up[3];
    cam->GetPosition(pos); cam->GetFocalPoint(fp); cam->GetViewUp(up);
    const TubeCAD::Geometry::Vector3 eye(pos[0] - fp[0], pos[1] - fp[1], pos[2] - fp[2]);
    m_viewCube->setCameraOrientation(eye, TubeCAD::Geometry::Vector3(up[0], up[1], up[2]));

    if (!m_applyingPose && m_normalFlipState.flipSign < 0 && eye.length() > 1e-6 &&
        m_normalFlipState.lastEyeDir.length() > 1e-6) {
        constexpr double kCos5Deg = 0.9961946980917455;
        if (eye.normalized().dot(m_normalFlipState.lastEyeDir.normalized()) < kCos5Deg) {
            m_normalFlipState.flipSign = 1;
            m_viewCube->setNormalFlipSign(1);
        }
    }
}

void ViewAndShortcutController::applyCameraPose(const TubeCAD::Model::StandardViewSpec& pose, bool pushHistory)
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    vtkCamera* cam = m_vtkWidget->getRenderer()->GetActiveCamera();
    if (!cam) return;

    m_applyingPose = true;
    double pos[3], fp[3], up[3];
    cam->GetPosition(pos); cam->GetFocalPoint(fp); cam->GetViewUp(up);
    TubeCAD::Geometry::Vector3 curEye(pos[0] - fp[0], pos[1] - fp[1], pos[2] - fp[2]);
    if (curEye.length() < 25.0) {
        m_vtkWidget->getRenderer()->ResetCamera();
        cam->GetPosition(pos); cam->GetFocalPoint(fp);
        curEye = TubeCAD::Geometry::Vector3(pos[0] - fp[0], pos[1] - fp[1], pos[2] - fp[2]);
    }
    const double dist = std::max(50.0, curEye.length());
    if (pushHistory && curEye.length() > 1e-6) {
        m_viewHistory.push_back({QStringLiteral("Prev"), curEye.normalized(), {up[0], up[1], up[2]}});
        if (m_viewHistory.size() > 12) m_viewHistory.erase(m_viewHistory.begin());
    }

    const auto d = pose.eyeDirection.normalized();
    cam->SetPosition(fp[0] + d.x() * dist, fp[1] + d.y() * dist, fp[2] + d.z() * dist);
    cam->SetViewUp(pose.viewUp.x(), pose.viewUp.y(), pose.viewUp.z());
    m_vtkWidget->getRenderer()->ResetCameraClippingRange();
    if (m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
    m_applyingPose = false;
    syncCameraToViewCube();
    emit statusMessage(tr("View: %1").arg(pose.label));
}

void ViewAndShortcutController::applyViewById(const QString& viewId)
{
    m_normalFlipState.flipSign = 1;
    if (m_viewCube) m_viewCube->setNormalFlipSign(1);
    applyCameraPose(TubeCAD::Model::ViewOrientationMath::findStandardView(viewId, m_axoMode), true);
}

void ViewAndShortcutController::rollCamera90(bool clockwise)
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    vtkCamera* cam = m_vtkWidget->getRenderer()->GetActiveCamera();
    if (!cam) return;
    double pos[3], fp[3], up[3];
    cam->GetPosition(pos); cam->GetFocalPoint(fp); cam->GetViewUp(up);
    const TubeCAD::Geometry::Vector3 eye(pos[0] - fp[0], pos[1] - fp[1], pos[2] - fp[2]);
    const auto newUp = TubeCAD::Model::ViewOrientationMath::rollViewUp90Deg(eye, {up[0], up[1], up[2]}, clockwise);
    applyCameraPose({QStringLiteral("roll"), clockwise ? tr("Roll +90°") : tr("Roll -90°"), eye.normalized(), newUp}, true);
}

std::optional<TubeCAD::Geometry::Plane> ViewAndShortcutController::resolveTargetNormalPlane(QString& outName, QString& outKey) const
{
    if (m_sketchSession && m_sketchSession->currentSketch()) {
        outName = m_sketchSession->currentSketch()->name();
        outKey = QStringLiteral("sketch_%1").arg(m_sketchSession->currentSketch()->id());
        return m_sketchSession->currentSketch()->plane();
    }
    if (m_selectedSolidFacePlane.has_value()) {
        outName = m_selectedSolidFaceLabel.isEmpty() ? QStringLiteral("Solid Face") : m_selectedSolidFaceLabel;
        outKey = QStringLiteral("solid_face_sel");
        return *m_selectedSolidFacePlane;
    }
    int planeId = m_selectedPlaneId;
    if (planeId == 0 && m_refPlaneVis) planeId = m_refPlaneVis->selectedPlaneId();
    if (planeId != 0) {
        if (m_partDocument) {
            if (const auto* rp = m_partDocument->referencePlane(planeId)) {
                outName = rp->name; outKey = QStringLiteral("pl_%1").arg(planeId); return rp->plane;
            }
        }
        if (planeId == -1) { outName = QStringLiteral("Front Plane (XY)"); outKey = QStringLiteral("pl_-1"); return TubeCAD::Geometry::Plane::XY(); }
        if (planeId == -2) { outName = QStringLiteral("Top Plane (XZ)");   outKey = QStringLiteral("pl_-2"); return TubeCAD::Geometry::Plane::XZ(); }
        if (planeId == -3) { outName = QStringLiteral("Right Plane (YZ)"); outKey = QStringLiteral("pl_-3"); return TubeCAD::Geometry::Plane::YZ(); }
    }
    if (m_vtkWidget && m_vtkWidget->getRenderer() && m_vtkWidget->getRenderer()->GetActiveCamera()) {
        vtkCamera* cam = m_vtkWidget->getRenderer()->GetActiveCamera();
        double pos[3], fp[3]; cam->GetPosition(pos); cam->GetFocalPoint(fp);
        const TubeCAD::Geometry::Vector3 curEye(pos[0] - fp[0], pos[1] - fp[1], pos[2] - fp[2]);
        const auto nearPl = TubeCAD::Model::ViewOrientationMath::nearestGlobalCoordinatePlane(
            curEye, TubeCAD::Geometry::Point3(fp[0], fp[1], fp[2]));
        const auto n = nearPl.normal();
        if (std::abs(n.z()) > 0.9)      { outName = QStringLiteral("Front/Back (XY)"); outKey = QStringLiteral("near_xy"); }
        else if (std::abs(n.x()) > 0.9) { outName = QStringLiteral("Right/Left (YZ)"); outKey = QStringLiteral("near_yz"); }
        else                            { outName = QStringLiteral("Top/Bottom (XZ)"); outKey = QStringLiteral("near_xz"); }
        return nearPl;
    }
    outName = QStringLiteral("Front Plane (XY)"); outKey = QStringLiteral("pl_-1");
    return TubeCAD::Geometry::Plane::XY();
}

void ViewAndShortcutController::triggerNormalTo()
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    QString targetName, targetKey;
    const auto planeOpt = resolveTargetNormalPlane(targetName, targetKey);
    if (!planeOpt.has_value()) return;

    vtkCamera* cam = m_vtkWidget->getRenderer()->GetActiveCamera();
    double pos[3], fp[3]; cam->GetPosition(pos); cam->GetFocalPoint(fp);
    const TubeCAD::Geometry::Vector3 curEye(pos[0] - fp[0], pos[1] - fp[1], pos[2] - fp[2]);
    const double dist = std::max(10.0, curEye.length());
    const auto pose3d = TubeCAD::Model::ViewOrientationMath::computeNormalToPose(
        targetKey, *planeOpt, dist, curEye, m_normalFlipState);
    const auto eyeDir = (pose3d.position - pose3d.focalPoint).normalized();
    if (m_viewCube) m_viewCube->setNormalFlipSign(pose3d.flipSign);
    const QString lbl = QStringLiteral("Normal To %1 (%2)").arg(
        targetName, pose3d.flipSign < 0 ? QStringLiteral("-N 180°") : QStringLiteral("+N"));
    applyCameraPose({QStringLiteral("normal"), lbl, eyeDir, pose3d.viewUp}, true);
}

void ViewAndShortcutController::triggerNormalToPlane(int planeId)
{
    if (planeId == 0) return;
    m_selectedSolidFacePlane.reset();
    m_selectedPlaneId = planeId;
    triggerNormalTo();
}

void ViewAndShortcutController::triggerNormalToSolidFace(int vtkScreenX, int vtkScreenY)
{
    if (!m_vtkWidget) return;
    const auto faceInfo = m_vtkWidget->pickFaceAtScreenPos(vtkScreenX, vtkScreenY);
    if (!faceInfo.isValid || !faceInfo.isPlanar) return;
    const gp_Pnt o = faceInfo.plane.Location();
    const gp_Dir n = faceInfo.plane.Axis().Direction();
    const gp_Dir x = faceInfo.plane.XAxis().Direction();
    setSelectedSolidFacePlane(TubeCAD::Geometry::Plane(
        {o.X(), o.Y(), o.Z()}, {n.X(), n.Y(), n.Z()}, {x.X(), x.Y(), x.Z()}), tr("Solid Face"));
    triggerNormalTo();
}
