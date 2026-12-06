/**
 * @file FusionShellController.cpp
 * @brief Autodesk Fusion 360 5-Zone UI Shell layout, theming, HUD, browser, and timeline wiring
 */

#include "FusionShellController.h"

#include "viewer/VTKViewerWidget.h"

#include <QAction>
#include <QDockWidget>
#include <QEvent>
#include <QLayout>
#include <QMainWindow>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <vtkActor.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

#ifdef TUBECAD_HAS_FUSION_SHELL
#include "FusionRibbonSpecs.h"
#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/UI/Shell/ParametricTimelineBar.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <TubeCAD/UI/Shell/ThemeManager.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Shell/WorkflowRibbonBar.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>

namespace {

void attachChromeToolBar(QMainWindow* mw, Qt::ToolBarArea area,
                         const QString& objName, QWidget* content, QBoxLayout* fallbackLayout)
{
    if (!mw) { fallbackLayout->addWidget(content, 0); return; }
    content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* bar = new QToolBar(objName, mw);
    bar->setObjectName(objName);
    bar->setMovable(false);
    bar->setFloatable(false);
    bar->setAllowedAreas(area);
    bar->setContentsMargins(0, 0, 0, 0);
    bar->setContextMenuPolicy(Qt::PreventContextMenu);
    if (QLayout* lay = bar->layout()) { lay->setContentsMargins(0, 0, 0, 0); lay->setSpacing(0); }
    bar->addWidget(content);
    if (QAction* act = bar->toggleViewAction()) act->setVisible(false);
    mw->addToolBar(area, bar);
}

} // namespace
#endif

FusionShellController::FusionShellController(QMainWindow* mainWindow,
                                             VTKViewerWidget* vtkWidget,
                                             QObject* parent)
    : QObject(parent)
    , m_mainWindow(mainWindow)
    , m_vtkWidget(vtkWidget)
{
#ifdef TUBECAD_HAS_FUSION_SHELL
    m_themeManager = new TubeCAD::UI::ThemeManager(this);
    connect(m_themeManager, &TubeCAD::UI::ThemeManager::themeChanged,
            this, [this](TubeCAD::UI::FusionTheme theme) {
        if (m_workflowRibbon) m_workflowRibbon->setThemeDisplay(theme);
        applyViewportBackgroundForTheme();
        emit themeDisplayUpdated(TubeCAD::UI::ThemeManager::themeDisplayName(theme));
    });
#endif
}

QWidget* FusionShellController::buildCentralFiveZoneContainer()
{
    auto* container = new QWidget(m_mainWindow);
    container->setObjectName(QStringLiteral("FusionCentralContainer"));
    auto* layout = new QVBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

#ifdef TUBECAD_HAS_FUSION_SHELL
    // Zone 1: Full-width Top Workflow Ribbon Bar above Left/Right docks
    m_workflowRibbon = new TubeCAD::UI::WorkflowRibbonBar(container);
    attachChromeToolBar(m_mainWindow, Qt::TopToolBarArea,
                        QStringLiteral("FusionTopRibbonBar"), m_workflowRibbon, layout);

    connect(m_workflowRibbon, &TubeCAD::UI::WorkflowRibbonBar::commandTriggered,
            this, [this](const QString& commandId) {
        const auto it = m_commandHandlers.constFind(commandId);
        if (it == m_commandHandlers.constEnd() || !it.value()) return;
        QToolButton* btn = m_workflowRibbon ? m_workflowRibbon->actionButton(commandId) : nullptr;
        const bool checked = (btn != nullptr && btn->isCheckable()) ? btn->isChecked() : false;
        it.value()(checked);
    });
    connect(m_workflowRibbon, &TubeCAD::UI::WorkflowRibbonBar::themeToggleRequested,
            this, &FusionShellController::toggleTheme);
    connect(m_workflowRibbon, &TubeCAD::UI::WorkflowRibbonBar::finishSketchRequested,
            this, &FusionShellController::finishSketchRequested);
    connect(m_workflowRibbon, &TubeCAD::UI::WorkflowRibbonBar::workspaceModeChanged,
            this, [this](TubeCAD::App::WorkspaceMode mode) {
        if (mode == TubeCAD::App::WorkspaceMode::FabricateCAM) {
            if (m_workflowRibbon) m_workflowRibbon->setActiveTab(TubeCAD::App::WorkflowTab::InspectExport);
            setModeBadge(QStringLiteral("FABRICATE"), false);
            emit statusMessage(tr("Switched to FABRICATE workspace (Unfold & Laser Export)"));
        } else {
            if (m_workflowRibbon &&
                m_workflowRibbon->activeTab() == TubeCAD::App::WorkflowTab::InspectExport) {
                m_workflowRibbon->setActiveTab(TubeCAD::App::WorkflowTab::ScanPrep);
            }
            setModeBadge(QStringLiteral("DESIGN"), false);
            emit statusMessage(tr("Switched to DESIGN workspace (Scan-Referenced CAD)"));
        }
    });

    // Zone 3: 3D VTK Viewport + Floating HUD & Command Card Overlays
    if (m_vtkWidget) {
        m_vtkWidget->setParent(container);
        layout->addWidget(m_vtkWidget, 1);

        m_viewportHud = new TubeCAD::UI::ViewportHudOverlay(m_vtkWidget);
        m_viewportHud->show();

        m_floatingCommandCard = new TubeCAD::UI::FloatingCommandCard(m_vtkWidget);
        m_floatingCommandCard->hide();
        m_floatingCommandCard->installEventFilter(this);

        m_vtkWidget->installEventFilter(this);
        wireViewportHudSignals();
        repositionViewportOverlays();
    }

    // Zone 5: Full-width Bottom Parametric Timeline & Guided Prompt Bar
    m_timelineBar = new TubeCAD::UI::ParametricTimelineBar(container);
    m_timelineBar->addNode(QStringLiteral("origin"), QStringLiteral("Origin (World XYZ)"),
                           QStringLiteral("align_321"));
    m_timelineBar->setSelectedNode(QStringLiteral("origin"));
    m_timelineBar->setModeBadge(QStringLiteral("DESIGN"), false);
    m_timelineBar->setPolygonStatus(QStringLiteral("0 tris"));
    connect(m_timelineBar, &TubeCAD::UI::ParametricTimelineBar::nodeActivated,
            this, [this](const QString& nodeId) {
        if (nodeId == QStringLiteral("origin") && m_vtkWidget) m_vtkWidget->resetCamera();
        emit statusMessage(tr("Timeline node selected: %1").arg(nodeId));
    });
    attachChromeToolBar(m_mainWindow, Qt::BottomToolBarArea,
                        QStringLiteral("FusionBottomTimelineBar"), m_timelineBar, layout);
#else
    if (m_vtkWidget) {
        m_vtkWidget->setParent(container);
        layout->addWidget(m_vtkWidget, 1);
    }
#endif
    return container;
}

QDockWidget* FusionShellController::buildSceneBrowserDock()
{
#ifdef TUBECAD_HAS_FUSION_SHELL
    m_sceneBrowserDock = new QDockWidget(tr("Scene Browser"), m_mainWindow);
    m_sceneBrowserDock->setObjectName(QStringLiteral("SceneBrowserDock"));
    m_sceneBrowserDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

    m_sceneBrowser = new TubeCAD::UI::SceneBrowserPanel(m_sceneBrowserDock);
    m_sceneBrowser->addItem(TubeCAD::UI::SceneBrowserPanel::Category::ReferenceDatums,
                            QStringLiteral("datum_xy"), QStringLiteral("XY Plane (Front)"), true, false);
    m_sceneBrowser->addItem(TubeCAD::UI::SceneBrowserPanel::Category::ReferenceDatums,
                            QStringLiteral("datum_xz"), QStringLiteral("XZ Plane (Top)"), true, false);
    m_sceneBrowser->addItem(TubeCAD::UI::SceneBrowserPanel::Category::ReferenceDatums,
                            QStringLiteral("datum_yz"), QStringLiteral("YZ Plane (Right)"), true, false);
    m_sceneBrowser->setDfmStatusText(QStringLiteral("DFM: Ready"), TubeCAD::App::DiagnosticSeverity::Info);

    m_sceneBrowserDock->setWidget(m_sceneBrowser);
    wireSceneBrowserSignals();
    return m_sceneBrowserDock;
#else
    return nullptr;
#endif
}

void FusionShellController::registerCommand(const QString& commandId, std::function<void(bool)> handler)
{
    m_commandHandlers.insert(commandId, std::move(handler));
}

bool FusionShellController::triggerCommand(const QString& commandId)
{
    const auto it = m_commandHandlers.constFind(commandId);
    if (it == m_commandHandlers.constEnd() || !it.value()) return false;
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (QToolButton* btn = m_workflowRibbon ? m_workflowRibbon->actionButton(commandId) : nullptr; btn && btn->isCheckable()) {
        btn->setChecked(!btn->isChecked());
        emit commandInvoked(commandId);
        it.value()(btn->isChecked());
        return true;
    }
#endif
    emit commandInvoked(commandId);
    it.value()(false);
    return true;
}

bool FusionShellController::invokeCommand(const QString& commandId, bool checked)
{
    const auto it = m_commandHandlers.constFind(commandId);
    if (it == m_commandHandlers.constEnd() || !it.value()) return false;
    emit commandInvoked(commandId);
    it.value()(checked);
    return true;
}

void FusionShellController::populateDefaultWorkflowTabs()
{
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (!m_workflowRibbon) return;
    m_workflowRibbon->clearActions();
    for (const auto& s : TubeCAD::AppShell::kRibbonSpecs) {
        m_workflowRibbon->addTabAction(
            s.tab, QString::fromUtf8(s.group), QString::fromUtf8(s.id),
            QString::fromUtf8(s.label), QString::fromUtf8(s.icon),
            QString::fromUtf8(s.tooltip), s.checkable);
    }
#endif
}

void FusionShellController::applyDefaultTheme()
{
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (!m_themeManager || !m_mainWindow) return;
    m_themeManager->applyTheme(m_mainWindow, TubeCAD::UI::FusionTheme::PhotoBoothLight);
    if (m_workflowRibbon) m_workflowRibbon->setThemeDisplay(TubeCAD::UI::FusionTheme::PhotoBoothLight);
    applyViewportBackgroundForTheme();
    emit themeDisplayUpdated(currentThemeDisplayName());
#endif
}

void FusionShellController::toggleTheme()
{
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (!m_themeManager || !m_mainWindow) return;
    m_themeManager->toggleTheme(m_mainWindow);
    emit statusMessage(tr("Theme switched to %1").arg(currentThemeDisplayName()));
#endif
}

QString FusionShellController::currentThemeDisplayName() const
{
#ifdef TUBECAD_HAS_FUSION_SHELL
    return m_themeManager
        ? TubeCAD::UI::ThemeManager::themeDisplayName(m_themeManager->currentTheme())
        : QStringLiteral("Photo Booth");
#else
    return QStringLiteral("Default");
#endif
}

void FusionShellController::applyViewportBackgroundForTheme()
{
#ifdef TUBECAD_HAS_FUSION_SHELL
    vtkRenderer* renderer = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!renderer || !m_themeManager) return;

    if (m_themeManager->currentTheme() == TubeCAD::UI::FusionTheme::DarkSky) {
        renderer->SetBackground(0x1A / 255.0, 0x1F / 255.0, 0x26 / 255.0);
        renderer->SetBackground2(0x28 / 255.0, 0x2E / 255.0, 0x36 / 255.0);
    } else {
        renderer->SetBackground(0xD6 / 255.0, 0xDC / 255.0, 0xE3 / 255.0);
        renderer->SetBackground2(0xE8 / 255.0, 0xEC / 255.0, 0xEF / 255.0);
    }
    renderer->GradientBackgroundOn();
    if (m_vtkWidget->isVisible() && m_vtkWidget->renderWindow()) {
        m_vtkWidget->renderWindow()->Render();
    }
#endif
}

void FusionShellController::wireViewportHudSignals()
{
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (!m_viewportHud) return;

    connect(m_viewportHud, &TubeCAD::UI::ViewportHudOverlay::stlOpacityChanged,
            this, [this](double opacity01) {
        if (m_vtkWidget) m_vtkWidget->setMeshOpacity(opacity01);
        emit stlTransparencySynced(opacity01 < 0.5);
        emit statusMessage(tr("STL opacity: %1%").arg(static_cast<int>(std::lround(opacity01 * 100.0))));
    });
    connect(m_viewportHud, &TubeCAD::UI::ViewportHudOverlay::stlLockToggled,
            this, [this](bool locked) {
        if (m_vtkWidget && m_vtkWidget->meshActor()) m_vtkWidget->meshActor()->SetPickable(locked ? 0 : 1);
        if (m_sceneBrowser) m_sceneBrowser->setItemLocked(QStringLiteral("stl_scan"), locked);
        emit statusMessage(locked ? tr("STL mesh locked (accidental picking prevented)")
                                  : tr("STL mesh unlocked for picking"));
    });
    connect(m_viewportHud, &TubeCAD::UI::ViewportHudOverlay::cropBoxToggled,
            this, [this](bool enabled) {
        emit cropBoxToggledRequested(enabled);
    });
    connect(m_viewportHud, &TubeCAD::UI::ViewportHudOverlay::liveSliceToggled,
            this, [this](bool enabled) {
        emit liveSliceToggledRequested(enabled);
    });
    connect(m_viewportHud, &TubeCAD::UI::ViewportHudOverlay::autoClipToggled,
            this, [this](bool enabled) {
        emit autoClipToggledRequested(enabled);
    });
    connect(m_viewportHud, &TubeCAD::UI::ViewportHudOverlay::measureClicked,
            this, [this]() {
        emit measurePickRequested();
    });
#endif
}

void FusionShellController::wireSceneBrowserSignals()
{
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (!m_sceneBrowser) return;

    connect(m_sceneBrowser, &TubeCAD::UI::SceneBrowserPanel::itemVisibilityToggled,
            this, [this](const QString& id, bool visible) {
        if (id == QStringLiteral("stl_scan")) {
            if (m_vtkWidget) m_vtkWidget->setMeshVisible(visible);
            emit statusMessage(visible ? tr("STL scan visible") : tr("STL scan hidden"));
        } else if (id.startsWith(QStringLiteral("datum_"))) {
            emit datumItemVisibilityRequested(id, visible);
        } else if (id.startsWith(QStringLiteral("sketch_"))) {
            bool ok = false;
            const int sketchId = id.mid(7).toInt(&ok);
            if (ok) {
                emit sketchVisibilityRequested(sketchId, visible);
                emit statusMessage(visible ? tr("Sketch #%1 visible").arg(sketchId) : tr("Sketch #%1 hidden").arg(sketchId));
            }
        } else if (id.startsWith(QStringLiteral("body_"))) {
            bool ok = false;
            const int bodyId = id.mid(5).toInt(&ok);
            if (ok) {
                emit solidBodyVisibilityChanged(bodyId, visible);
                emit statusMessage(visible ? tr("Body #%1 visible").arg(bodyId) : tr("Body #%1 hidden").arg(bodyId));
            }
        } else if (id.startsWith(QStringLiteral("feature_")) ||
                   id == QStringLiteral("bent_step")) {
            emit featureShapeVisibilityRequested(visible);
            emit statusMessage(visible ? tr("3D body visible") : tr("3D body hidden"));
        }
    });
    connect(m_sceneBrowser, &TubeCAD::UI::SceneBrowserPanel::itemLockToggled,
            this, [this](const QString& id, bool locked) {
        if (id == QStringLiteral("stl_scan")) {
            if (m_viewportHud) m_viewportHud->setStlLocked(locked);
            if (m_vtkWidget && m_vtkWidget->meshActor()) m_vtkWidget->meshActor()->SetPickable(locked ? 0 : 1);
            emit statusMessage(locked ? tr("STL scan locked") : tr("STL scan unlocked"));
        }
    });
#endif
}

bool FusionShellController::eventFilter(QObject* watched, QEvent* event)
{
    if (event != nullptr) {
        if (watched == m_vtkWidget &&
            (event->type() == QEvent::Resize || event->type() == QEvent::Show)) {
            repositionViewportOverlays();
        }
#ifdef TUBECAD_HAS_FUSION_SHELL
        else if (watched == m_floatingCommandCard &&
                 (event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest)) {
            repositionViewportOverlays();
        }
#endif
    }
    return QObject::eventFilter(watched, event);
}

void FusionShellController::repositionViewportOverlays()
{
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_repositioningOverlays || !m_vtkWidget) return;
    m_repositioningOverlays = true;
    const QRect viewportRect = m_vtkWidget->rect();
    if (m_viewportHud && !m_viewportHud->isHidden()) m_viewportHud->repositionInParent(viewportRect);
    emit viewportResized(viewportRect);
    if (m_floatingCommandCard && m_floatingCommandCard->isVisible()) {
        const bool compact = m_floatingCommandCard->isModernCompactMode();
        const int topMargin = compact ? 12 : 64;
        constexpr int kCardBottomMargin = 12;
        if (QLayout* lay = m_floatingCommandCard->layout()) lay->activate();
        const int maxW = std::min(m_floatingCommandCard->maximumWidth(), std::max(244, viewportRect.width() - 24));
        const int maxH = std::max(220, viewportRect.height() - (topMargin + kCardBottomMargin));
        m_floatingCommandCard->setMaximumHeight(maxH);
        QSize sz = m_floatingCommandCard->sizeHint().expandedTo(m_floatingCommandCard->minimumSizeHint());
        sz.setWidth(std::min(sz.width(), maxW));
        sz.setHeight(std::min(sz.height(), maxH));
        m_floatingCommandCard->resize(sz);
        const int w = m_floatingCommandCard->width();
        const int h = m_floatingCommandCard->height();
        int x = compact ? 12 : std::max(12, viewportRect.width() - w - 12);
        int y = (viewportRect.height() >= topMargin + h + kCardBottomMargin)
            ? topMargin
            : std::max(12, viewportRect.height() - h - kCardBottomMargin);
        if (compact && m_floatingCommandCard->isUserDragged()) {
            x = std::clamp(m_floatingCommandCard->x(), 8, std::max(8, viewportRect.width() - w - 8));
            y = std::clamp(m_floatingCommandCard->y(), 8, std::max(8, viewportRect.height() - h - 8));
        }
        m_floatingCommandCard->move(x, y);
        m_floatingCommandCard->raise();
    }
    m_repositioningOverlays = false;
#endif
}

QString FusionShellController::formatCompactTriangleCount(qint64 count)
{
    if (count >= 1000000) return QStringLiteral("%1M").arg(static_cast<double>(count) / 1e6, 0, 'f', 2);
    if (count >= 100000)  return QStringLiteral("%1k").arg(static_cast<double>(count) / 1e3, 0, 'f', 0);
    if (count >= 1000)    return QStringLiteral("%1k").arg(static_cast<double>(count) / 1e3, 0, 'f', 1);
    return QString::number(count);
}

#ifdef TUBECAD_HAS_FUSION_SHELL
void FusionShellController::setSketchModeActive(bool active)
{
    if (m_workflowRibbon) m_workflowRibbon->setSketchModeActive(active);
    if (m_viewportHud) m_viewportHud->setSketchControlsVisible(active);
    setModeBadge(active ? QStringLiteral("SKETCH 2D") : QStringLiteral("DESIGN"), active);
    emit sketchModeUiChanged(active);
}

void FusionShellController::setModeBadge(const QString& text, bool sketchAccent) { if (m_timelineBar) m_timelineBar->setModeBadge(text, sketchAccent); }
void FusionShellController::setPromptText(const QString& text) { if (m_timelineBar) m_timelineBar->setPromptText(text); emit promptTextChanged(text); }
void FusionShellController::setPolygonStatus(const QString& text) { if (m_timelineBar) m_timelineBar->setPolygonStatus(text); emit polygonStatusChanged(text); }
void FusionShellController::setStlOpacityUi(double opacity01) { if (m_viewportHud) m_viewportHud->setStlOpacity(opacity01); emit stlOpacityUiChanged(opacity01); }
void FusionShellController::showFloatingCommandCard() { if (m_floatingCommandCard) { m_floatingCommandCard->show(); repositionViewportOverlays(); if (m_vtkWidget) m_vtkWidget->setFocus(); } }
void FusionShellController::hideFloatingCommandCard() { if (m_floatingCommandCard) { m_floatingCommandCard->clearCard(); m_floatingCommandCard->hide(); if (m_vtkWidget) m_vtkWidget->setFocus(); } }

void FusionShellController::setRibbonActionChecked(const QString& commandId, bool checked)
{
    if (QToolButton* btn = m_workflowRibbon ? m_workflowRibbon->actionButton(commandId) : nullptr) {
        const QSignalBlocker blocker(btn);
        btn->setChecked(checked);
    }
    emit ribbonActionCheckedChanged(commandId, checked);
}

void FusionShellController::addBrowserAndTimelineItem(
    TubeCAD::UI::SceneBrowserPanel::Category category,
    const QString& id, const QString& browserLabel,
    const QString& timelineLabel, const QString& iconName, bool locked)
{
    if (m_sceneBrowser) m_sceneBrowser->addItem(category, id, browserLabel, true, locked);
    if (m_timelineBar) {
        m_timelineBar->addNode(id, timelineLabel, iconName);
        m_timelineBar->setSelectedNode(id);
    }
    emit sceneBrowserDataChanged();
}

void FusionShellController::recordScanLoaded(
    const QString& fileName, qint64 rawTriangles, qint64 displayTriangles, bool decimated)
{
    const bool locked = m_viewportHud ? m_viewportHud->isStlLocked() : false;
    if (m_vtkWidget && m_vtkWidget->meshActor()) m_vtkWidget->meshActor()->SetPickable(locked ? 0 : 1);
    const QString label = decimated
        ? (displayTriangles > 0
            ? QStringLiteral("%1 (%2 raw / %3 LOD)").arg(fileName,
                  formatCompactTriangleCount(rawTriangles), formatCompactTriangleCount(displayTriangles))
            : QStringLiteral("%1 (%2 raw / 0 cropped)").arg(fileName,
                  formatCompactTriangleCount(rawTriangles)))
        : QStringLiteral("%1 (%L2 tris)").arg(fileName).arg(rawTriangles);
    addBrowserAndTimelineItem(TubeCAD::UI::SceneBrowserPanel::Category::Scans,
        QStringLiteral("stl_scan"), label, QStringLiteral("STL Scan: %1").arg(fileName),
        QStringLiteral("import_stl"), locked);
}

void FusionShellController::recordSketchAdded(int sketchId, const QString& name)
{
    addBrowserAndTimelineItem(TubeCAD::UI::SceneBrowserPanel::Category::Sketches,
        QStringLiteral("sketch_%1").arg(sketchId), name, name, QStringLiteral("sketch_new"));
}

void FusionShellController::recordSketchRemoved(int sketchId)
{
    const QString id = QStringLiteral("sketch_%1").arg(sketchId);
    if (m_sceneBrowser) m_sceneBrowser->removeItem(id);
    if (m_timelineBar) m_timelineBar->removeNode(id);
    emit sceneBrowserDataChanged();
}

void FusionShellController::recordFeatureAdded(int featureId, const QString& name)
{
    addBrowserAndTimelineItem(TubeCAD::UI::SceneBrowserPanel::Category::SolidBodies,
        QStringLiteral("feature_%1").arg(featureId), name, name, QStringLiteral("extrude"));
}

void FusionShellController::recordFeatureRemoved(int featureId)
{
    const QString id = QStringLiteral("feature_%1").arg(featureId);
    if (m_sceneBrowser) m_sceneBrowser->removeItem(id);
    if (m_timelineBar) m_timelineBar->removeNode(id);
    emit sceneBrowserDataChanged();
}

void FusionShellController::recordTubeAdded(const QString& id, const QString& label)
{
    addBrowserAndTimelineItem(TubeCAD::UI::SceneBrowserPanel::Category::RollCageTubes,
        id, label, label, QStringLiteral("tube_route"));
}

void FusionShellController::recordBentStepLoaded(const QString& fileName)
{
    const QString label = QStringLiteral("Bent STEP: %1").arg(fileName);
    addBrowserAndTimelineItem(TubeCAD::UI::SceneBrowserPanel::Category::SolidBodies,
        QStringLiteral("bent_step"), label, label, QStringLiteral("import_step"));
}
#else
void FusionShellController::setSketchModeActive(bool) {}
void FusionShellController::setModeBadge(const QString&, bool) {}
void FusionShellController::setPromptText(const QString&) {}
void FusionShellController::setPolygonStatus(const QString&) {}
void FusionShellController::setRibbonActionChecked(const QString&, bool) {}
void FusionShellController::setStlOpacityUi(double) {}
void FusionShellController::showFloatingCommandCard() {}
void FusionShellController::hideFloatingCommandCard() {}
void FusionShellController::recordScanLoaded(const QString&, qint64, qint64, bool) {}
void FusionShellController::recordSketchAdded(int, const QString&) {}
void FusionShellController::recordSketchRemoved(int) {}
void FusionShellController::recordFeatureAdded(int, const QString&) {}
void FusionShellController::recordFeatureRemoved(int) {}
void FusionShellController::recordTubeAdded(const QString&, const QString&) {}
void FusionShellController::recordBentStepLoaded(const QString&) {}
#endif
