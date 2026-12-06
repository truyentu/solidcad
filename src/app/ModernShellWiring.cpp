// src/app/ModernShellWiring.cpp
#include "ModernShellWiring.h"

#include "CadEvaluateAndSketchPlaneController.h"
#include "DatumSelectionCoordinator.h"
#include "FusionShellController.h"
#include "MainWindow.h"
#include "MainWindowWorkbenchWiring.h"
#include "ModernRibbonSpecs.h"
#include "ModernShellHelpers.h"
#include "ParametricHistoryController.h"
#include "PlaneContextToolbar.h"
#include "ProjectPersistenceController.h"
#include "SheetMetalController.h"
#include "SheetMetalUiWiring.h"
#include "SketchConstraintController.h"
#include "SketchFabController.h"
#include "SketchSessionController.h"
#include "SolidToolController.h"
#include "SpatialCopilotController.h"
#include "TubeFrameController.h"
#include "ViewAndShortcutController.h"
#include "ui/FeatureTreeWidget.h"
#include "ui/RollCageDock.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/VTKViewerWidget.h"

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Documents/PartHistoryOps.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/UI/Shell/CommandManagerBarV2.h>
#include <TubeCAD/UI/Shell/DualZoneSidebarPanel.h>
#include <TubeCAD/UI/Shell/EngineeringStatusBarV2.h>
#include <TubeCAD/UI/Shell/HeadsUpViewPillV2.h>
#include <TubeCAD/UI/Shell/ModernHeaderBar.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <TubeCAD/UI/Shell/ThemeManager.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Shell/WorkflowRibbonBar.h>
#include <TubeCAD/UI/Widgets/CommandFinderPopup.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TubeCAD/UI/Widgets/SolidWorksWave2Widgets.h>

#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QEvent>
#include <QFileInfo>
#include <QLayout>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QShortcut>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidgetItem>
#include <QUndoStack>
#include <QVBoxLayout>

#include <vtkActor.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>
#include <set>

namespace TubeCAD::AppShell {
namespace {

class ModernShellCoordinator final : public QObject {
public:
    ModernShellCoordinator(
        const MainWindowWorkbenchRefs& r,
        ViewAndShortcutController* viewCtrl,
        ParametricHistoryController* historyCtrl,
        CadEvaluateAndSketchPlaneController* evalCtrl,
        DatumSelectionCoordinator* datumCoord)
        : QObject(r.mainWindow)
        , m_mw(r.mainWindow), m_vtk(r.vtkWidget), m_shell(r.fusionShell)
        , m_doc(r.partDocument ? *r.partDocument : nullptr)
        , m_ss(r.sketchSessionController ? *r.sketchSessionController : nullptr)
        , m_sc(r.sketchConstraintController ? *r.sketchConstraintController : nullptr)
        , m_sf(r.sketchFabController ? *r.sketchFabController : nullptr)
        , m_solid(r.solidToolController ? *r.solidToolController : nullptr)
        , m_tube(r.tubeFrameController ? *r.tubeFrameController : nullptr)
        , m_persist(r.persistenceController ? *r.persistenceController : nullptr)
        , m_undo(r.undoStack ? *r.undoStack : nullptr)
        , m_sketchStyle(r.sketchInteractorStyle ? r.sketchInteractorStyle->GetPointer() : nullptr)
        , m_viewCtrl(viewCtrl), m_historyCtrl(historyCtrl)
        , m_evalCtrl(evalCtrl), m_datumCoord(datumCoord)
        , m_featureDock(r.featureTreeDock ? *r.featureTreeDock : nullptr)
        , m_rollCageDock(r.rollCageDock ? *r.rollCageDock : nullptr)
        , m_propsDock(r.propertiesDock ? *r.propertiesDock : nullptr)
        , m_tubeListDock(r.tubeFeatureListDock ? *r.tubeFeatureListDock : nullptr)
    {
        m_syncTimer = new QTimer(this);
        m_syncTimer->setSingleShot(true);
        m_syncTimer->setInterval(0);
        connect(m_syncTimer, &QTimer::timeout, this, &ModernShellCoordinator::rebuildSidebarNow);

        setupTopChrome();
        setupDualZoneSidebar();
        setupViewportAndStatus();
        syncThemeNow();
        scheduleSidebarSync();
    }

private:
    void scheduleSidebarSync() { if (m_syncTimer) m_syncTimer->start(); }

    void setupTopChrome()
    {
        if (auto* oldTop = m_mw->findChild<QToolBar*>(QStringLiteral("FusionTopRibbonBar"))) oldTop->hide();

        auto* topHost = new QWidget(m_mw);
        topHost->setObjectName(QStringLiteral("ModernTopChromeHost"));
        auto* topLay = new QVBoxLayout(topHost);
        topLay->setContentsMargins(0, 0, 0, 0);
        topLay->setSpacing(0);

        m_header = new TubeCAD::UI::ModernHeaderBar(topHost);
        m_ribbon = new TubeCAD::UI::CommandManagerBarV2(topHost);
        const auto specs = buildModernRibbonSpecs();
        m_ribbon->setCommandSpecs(specs);
        topLay->addWidget(m_header);
        topLay->addWidget(m_ribbon);
        attachModernShellToolBar(m_mw, Qt::TopToolBarArea, QStringLiteral("ModernShellTopBar"), topHost);

        // Move native menuBar menus into [≡] TubeCAD button and hide native QMenuBar
        auto* appMenu = new QMenu(m_header);
        if (QMenuBar* mb = m_mw->menuBar()) {
            for (QAction* act : mb->actions()) appMenu->addAction(act);
            mb->hide();
        }
        appMenu->addSeparator();
        auto* panelsMenu = appMenu->addMenu(QStringLiteral("Workspace Panels"));
        m_panelsMenu = panelsMenu;
        auto* showTimelineAct = panelsMenu->addAction(QStringLiteral("Show Bottom Parametric Timeline"));
        showTimelineAct->setCheckable(true);
        showTimelineAct->setChecked(false);
        connect(showTimelineAct, &QAction::toggled, this, [this](bool on) {
            if (auto* oldBot = m_mw->findChild<QToolBar*>(QStringLiteral("FusionBottomTimelineBar"))) oldBot->setVisible(on);
        });
        if (m_rollCageDock) {
            auto* a = panelsMenu->addAction(QStringLiteral("Show Legacy Roll Cage Panel"));
            a->setCheckable(true); a->setChecked(false);
            connect(a, &QAction::toggled, m_rollCageDock, &QWidget::setVisible);
        }
        if (m_featureDock) {
            auto* a = panelsMenu->addAction(QStringLiteral("Show Legacy Feature Tree"));
            a->setCheckable(true); a->setChecked(false);
            connect(a, &QAction::toggled, m_featureDock, &QWidget::setVisible);
        }
        m_header->setAppMenu(appMenu);

        // Command Finder Popup anchored under header search pill
        m_finder = new TubeCAD::UI::CommandFinderPopup(m_mw);
        m_finder->setCommands(buildFinderCommandItems(specs));
        connect(m_header, &TubeCAD::UI::ModernHeaderBar::commandFinderRequested, this, [this]() {
            if (m_finder->isVisible()) { m_finder->hide(); return; }
            QWidget* btn = m_header->searchButton();
            const QPoint anchor = btn ? btn->mapTo(m_mw, QPoint(0, btn->height() + 4)) : QPoint(360, 38);
            m_finder->openAnchored(anchor, m_mw->rect());
        });
        connect(m_finder, &TubeCAD::UI::CommandFinderPopup::commandTriggered, this, [this](const QString& id) {
            dispatchRibbonCommand(id);
        });
        connect(m_finder, &TubeCAD::UI::CommandFinderPopup::locateRequested, this, [this](const QString& id) {
            m_ribbon->locateAndFlashCommand(id);
        });

        // Register part.rebuild command for header Rebuild button
        m_shell->registerCommand(QStringLiteral("part.rebuild"), [this](bool) {
            if (m_doc) m_doc->rebuild();
            if (m_ss) m_ss->updateFeatureVisualization();
            scheduleSidebarSync();
            if (m_statusBar) m_statusBar->setPromptText(QStringLiteral("Model rebuilt"), false);
        });

        connect(m_header, &TubeCAD::UI::ModernHeaderBar::quickCommandTriggered, this, [this](const QString& id) {
            dispatchRibbonCommand(id);
        });
        connect(m_header, &TubeCAD::UI::ModernHeaderBar::themeToggleRequested,
                m_shell, &FusionShellController::toggleTheme);
        connect(m_ribbon, &TubeCAD::UI::CommandManagerBarV2::commandTriggered, this, [this](const QString& id) {
            dispatchRibbonCommand(id);
        });
        connect(m_ribbon, &TubeCAD::UI::CommandManagerBarV2::finishSketchRequested,
                m_shell, &FusionShellController::finishSketchRequested);
        connect(m_ribbon, &TubeCAD::UI::CommandManagerBarV2::domainTabChanged, this, [this](TubeCAD::UI::ModernDomainTab tab) {
            if (m_shell && m_shell->ribbonBar()) {
                m_shell->ribbonBar()->setActiveTab(TubeCAD::UI::CommandManagerBarV2::toWorkflowTab(tab));
            }
        });
        connect(m_shell, &FusionShellController::ribbonActionCheckedChanged,
                m_ribbon, &TubeCAD::UI::CommandManagerBarV2::setActionChecked);
        connect(m_shell, &FusionShellController::sketchModeUiChanged, this, [this](bool active) {
            m_ribbon->setSketchModeActive(active);
            QString skName, plName;
            if (active && m_ss && m_ss->currentSketch()) {
                skName = m_ss->currentSketch()->name();
                plName = QStringLiteral("Plane");
            }
            m_header->setSketchContext(active, skName, plName);
            updateSketchDofUi();
        });

        // Connect Header Co-Pilot button & L0..L3 menu to SpatialCopilotController and hide old bottom strip
        if (auto* cop = m_mw->findChild<TubeCAD::SpatialCopilotController*>()) {
            m_copilot = cop;
            if (auto* strip = cop->modeStripWidget()) strip->hide();
            m_header->setCopilotLevelDisplay(static_cast<int>(cop->level()));
            connect(m_header, &TubeCAD::UI::ModernHeaderBar::copilotPaletteRequested,
                    cop, &TubeCAD::SpatialCopilotController::openCtrlKPalette);
            connect(m_header, &TubeCAD::UI::ModernHeaderBar::copilotLevelSelected, this, [cop](int lvl) {
                cop->setLevel(static_cast<TubeCAD::Workspace::CopilotLevel>(std::clamp(lvl, 0, 3)));
            });
            connect(cop, &TubeCAD::SpatialCopilotController::levelChanged, this, [this](TubeCAD::Workspace::CopilotLevel lvl) {
                if (m_header) m_header->setCopilotLevelDisplay(static_cast<int>(lvl));
            });
        }
        if (m_persist) {
            connect(m_persist, &ProjectPersistenceController::projectPathChanged, this, [this](const QString& path) {
                const QString title = path.isEmpty() ? QStringLiteral("Untitled") : QFileInfo(path).fileName();
                if (m_header) m_header->setDocumentTitle(title, false);
            });
        }
    }

    void dispatchRibbonCommand(const QString& id)
    {
        if (!m_shell) return;
        QToolButton* btn = m_ribbon ? m_ribbon->actionButton(id) : nullptr;
        if (btn && btn->isCheckable()) {
            m_shell->invokeCommand(id, btn->isChecked());
            return;
        }
        m_shell->triggerCommand(id);
    }

    void setupDualZoneSidebar()
    {
        if (m_shell && m_shell->sceneBrowserDock()) m_shell->sceneBrowserDock()->hide();
        if (m_featureDock) m_featureDock->hide();
        if (m_rollCageDock) m_rollCageDock->hide();
        if (m_propsDock) m_propsDock->hide();
        if (m_tubeListDock) m_tubeListDock->hide();

        m_sidebarDock = new QDockWidget(QStringLiteral("Design Tree"), m_mw);
        m_sidebarDock->setObjectName(QStringLiteral("ModernSidebarDock"));
        m_sidebarDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
        m_sidebarDock->setFeatures(QDockWidget::NoDockWidgetFeatures);
        auto* zeroTitle = new QWidget(m_sidebarDock);
        zeroTitle->setFixedHeight(0);
        m_sidebarDock->setTitleBarWidget(zeroTitle);

        m_sidebar = new TubeCAD::UI::DualZoneSidebarPanel(m_sidebarDock);
        m_sidebarDock->setWidget(m_sidebar);
        m_mw->addDockWidget(Qt::LeftDockWidgetArea, m_sidebarDock);
        m_mw->resizeDocks({m_sidebarDock}, {244}, Qt::Horizontal);

        // F9 shortcut toggles unified left sidebar
        auto* f9 = new QShortcut(QKeySequence(Qt::Key_F9), m_mw);
        connect(f9, &QShortcut::activated, this, [this]() {
            if (m_sidebarDock) m_sidebarDock->setVisible(!m_sidebarDock->isVisible());
        });

        // Zone A signals -> workbench
        connect(m_sidebar, &TubeCAD::UI::DualZoneSidebarPanel::historyItemSelected, this, [this](const QString& id) {
            if (id.startsWith(QLatin1String("datum_")) && m_datumCoord) {
                const int pid = DatumSelectionCoordinator::browserIdToPlaneId(id);
                if (pid != 0) { m_datumCoord->selectPlaneById(pid); return; }
            }
            if (m_shell && m_shell->sceneBrowser()) emit m_shell->sceneBrowser()->itemSelected(id);
        });
        connect(m_sidebar, &TubeCAD::UI::DualZoneSidebarPanel::historyItemDoubleClicked, this, [this](const QString& id) {
            if (id.startsWith(QLatin1String("feature_")) && m_historyCtrl) {
                m_historyCtrl->openEditFeatureCard(id.mid(8).toInt());
            } else if (id.startsWith(QLatin1String("sketch_")) && m_doc && m_ss) {
                if (auto* sk = m_doc->sketch(id.mid(7).toInt())) m_ss->onEditSketch(sk);
            }
        });
        connect(m_sidebar, &TubeCAD::UI::DualZoneSidebarPanel::historyItemContextMenuRequested,
                this, [this](const QString& id, const QPoint& gp) {
            if (m_historyCtrl) m_historyCtrl->showBrowserContextMenu(id, gp);
        });
        connect(m_sidebar, &TubeCAD::UI::DualZoneSidebarPanel::rollbackOrdinalDragged,
                this, [this](int ord) { if (m_historyCtrl) m_historyCtrl->rollbackToOrdinal(ord); scheduleSidebarSync(); });
        connect(m_sidebar, &TubeCAD::UI::DualZoneSidebarPanel::rollbackResetRequested,
                this, [this]() { if (m_historyCtrl) m_historyCtrl->rollToEnd(); scheduleSidebarSync(); });

        // Zone B signals -> SceneBrowserPanel & FusionShellController
        connect(m_sidebar, &TubeCAD::UI::DualZoneSidebarPanel::entitySelected, this, [this](const QString& id) {
            if (m_shell && m_shell->sceneBrowser()) {
                m_shell->sceneBrowser()->selectItemById(id);
                emit m_shell->sceneBrowser()->itemSelected(id);
            }
        });
        connect(m_sidebar, &TubeCAD::UI::DualZoneSidebarPanel::entityDoubleClicked, this, [this](const QString& id) {
            if (m_shell && m_shell->sceneBrowser()) emit m_shell->sceneBrowser()->itemDoubleClicked(id);
        });
        connect(m_sidebar, &TubeCAD::UI::DualZoneSidebarPanel::entityVisibilityToggled, this, [this](const QString& id, bool vis) {
            if (m_shell && m_shell->sceneBrowser()) {
                m_shell->sceneBrowser()->setItemVisible(id, vis);
                emit m_shell->sceneBrowser()->itemVisibilityToggled(id, vis);
            }
        });
        connect(m_sidebar, &TubeCAD::UI::DualZoneSidebarPanel::entityLockToggled, this, [this](const QString& id, bool locked) {
            if (m_shell && m_shell->sceneBrowser()) {
                m_shell->sceneBrowser()->setItemLocked(id, locked);
                emit m_shell->sceneBrowser()->itemLockToggled(id, locked);
            }
        });
        connect(m_sidebar, &TubeCAD::UI::DualZoneSidebarPanel::entityContextMenuRequested,
                this, [this](const QString& id, const QPoint& gp) {
            if (m_historyCtrl) m_historyCtrl->showBrowserContextMenu(id, gp);
        });

        // Auto-refresh triggers
        if (m_doc) {
            connect(m_doc, &TubeCAD::Model::PartDocument::featureAdded, this, [this](int) { scheduleSidebarSync(); });
            connect(m_doc, &TubeCAD::Model::PartDocument::featureRemoved, this, [this](int) { scheduleSidebarSync(); });
            connect(m_doc, &TubeCAD::Model::PartDocument::featureModified, this, [this](int) { scheduleSidebarSync(); });
            connect(m_doc, &TubeCAD::Model::PartDocument::sketchRemoved, this, [this](TubeCAD::Model::Sketch*) { scheduleSidebarSync(); });
            connect(m_doc, &TubeCAD::Model::PartDocument::recomputeFinished, this, [this]() { scheduleSidebarSync(); });
        }
        connect(m_shell, &FusionShellController::sceneBrowserDataChanged, this, [this]() { scheduleSidebarSync(); });
        if (m_solid) connect(m_solid, &SolidToolController::solidBodyUpdated, this, [this]() { scheduleSidebarSync(); });
        if (m_tube) connect(m_tube, &TubeFrameController::assemblyUpdated, this, [this]() { scheduleSidebarSync(); });
        if (m_undo) connect(m_undo, &QUndoStack::indexChanged, this, [this](int) { scheduleSidebarSync(); });
        if (m_ss) {
            connect(m_ss, &SketchSessionController::sketchModeExited, this, [this]() { scheduleSidebarSync(); updateSketchDofUi(); });
        }
    }

    void rebuildSidebarNow()
    {
        std::vector<TubeCAD::UI::SidebarHistoryEntry> smHist;
        if (m_sheetCtrl) m_sheetCtrl->appendSidebarHistoryEntries(smHist);
        syncDualZoneSidebarFromDocument(m_sidebar, m_doc, m_shell ? m_shell->sceneBrowser() : nullptr, smHist);
        if (m_sheetCtrl && m_sidebar) m_sheetCtrl->syncSidebarEntitiesAndDfm(m_sidebar);
    }

    void setupViewportAndStatus()
    {
        if (auto* card = m_shell->floatingCommandCard()) card->setModernCompactMode(true);
        if (m_viewCtrl) m_viewCtrl->setModernShellMode(true);
        if (auto* oldHud = m_shell->viewportHud()) oldHud->hide();
        if (auto* oldBot = m_mw->findChild<QToolBar*>(QStringLiteral("FusionBottomTimelineBar"))) oldBot->hide();
        if (QStatusBar* sb = m_mw->statusBar()) sb->hide();

        // Top-Center 6-icon HeadsUpViewPillV2
        m_headsUp = new TubeCAD::UI::HeadsUpViewPillV2(m_vtk);
        m_headsUp->repositionInParent(m_vtk->rect());
        m_headsUp->show();

        auto* legacyHud = m_shell->viewportHud();
        connect(m_headsUp, &TubeCAD::UI::HeadsUpViewPillV2::zoomFitRequested, this, [this]() {
            if (m_vtk) m_vtk->resetCamera();
        });
        connect(m_headsUp, &TubeCAD::UI::HeadsUpViewPillV2::section3DToggled, this, [this, legacyHud](bool on) {
            if (legacyHud) { legacyHud->setSection3DEnabled(on); emit legacyHud->section3DToggled(on); }
            else if (m_evalCtrl) m_evalCtrl->toggleSectionView3D(on);
        });
        connect(m_headsUp, &TubeCAD::UI::HeadsUpViewPillV2::orientPaletteRequested, this, [this]() {
            if (m_viewCtrl) m_viewCtrl->toggleSpacebarPalette();
        });
        connect(m_headsUp, &TubeCAD::UI::HeadsUpViewPillV2::normalToRequested, this, [this]() {
            if (m_viewCtrl) m_viewCtrl->triggerNormalTo();
        });
        connect(m_headsUp, &TubeCAD::UI::HeadsUpViewPillV2::displayStyleChanged, this, [this](TubeCAD::UI::DisplayStyleMode mode) {
            applyViewportDisplayStyle(m_vtk, mode);
        });
        connect(m_headsUp, &TubeCAD::UI::HeadsUpViewPillV2::stlOpacityChanged, this, [legacyHud](double v) {
            if (legacyHud) { legacyHud->setStlOpacity(v); emit legacyHud->stlOpacityChanged(v); }
        });
        connect(m_headsUp, &TubeCAD::UI::HeadsUpViewPillV2::stlLockToggled, this, [legacyHud](bool l) {
            if (legacyHud) { legacyHud->setStlLocked(l); emit legacyHud->stlLockToggled(l); }
        });
        connect(m_headsUp, &TubeCAD::UI::HeadsUpViewPillV2::cropBoxToggled, this, [legacyHud](bool e) {
            if (legacyHud) { legacyHud->setCropBoxEnabled(e); emit legacyHud->cropBoxToggled(e); }
        });
        connect(m_headsUp, &TubeCAD::UI::HeadsUpViewPillV2::liveSliceToggled, this, [legacyHud](bool e) {
            if (legacyHud) { legacyHud->setLiveSliceEnabled(e); emit legacyHud->liveSliceToggled(e); }
        });
        connect(m_headsUp, &TubeCAD::UI::HeadsUpViewPillV2::autoClipToggled, this, [legacyHud](bool e) {
            if (legacyHud) { legacyHud->setAutoClipEnabled(e); emit legacyHud->autoClipToggled(e); }
        });
        connect(m_shell, &FusionShellController::stlOpacityUiChanged, m_headsUp, &TubeCAD::UI::HeadsUpViewPillV2::setStlOpacity);
        connect(m_shell, &FusionShellController::viewportResized, m_headsUp, &TubeCAD::UI::HeadsUpViewPillV2::repositionInParent);

        // Single 26px Bottom Engineering Status Bar
        m_statusBar = new TubeCAD::UI::EngineeringStatusBarV2(m_mw);
        attachModernShellToolBar(m_mw, Qt::BottomToolBarArea, QStringLiteral("ModernBottomStatusBar"), m_statusBar);
        connect(m_shell, &FusionShellController::promptTextChanged, this, [this](const QString& txt) {
            if (m_statusBar) m_statusBar->setPromptText(txt, m_ss && m_ss->currentSketch() != nullptr);
        });
        connect(m_shell, &FusionShellController::statusMessage, this, [this](const QString& txt) {
            if (m_statusBar) m_statusBar->setPromptText(txt, false);
        });
        connect(m_shell, &FusionShellController::polygonStatusChanged,
                m_statusBar, &TubeCAD::UI::EngineeringStatusBarV2::setPolygonStatus);
        connect(m_statusBar, &TubeCAD::UI::EngineeringStatusBarV2::selectionFilterChanged, this, [this](int mode) {
            static const char* kNames[4] = {"All Entities", "Solid Faces", "Solid Edges", "Bodies"};
            if (m_vtk) m_vtk->setFaceSelectionModeEnabled(mode == TubeCAD::UI::EngineeringStatusBarV2::FilterFace);
            if (m_statusBar) m_statusBar->setPromptText(QStringLiteral("Selection Filter: %1").arg(QString::fromLatin1(kNames[std::clamp(mode, 0, 3)])), false);
        });

        if (m_sketchStyle) {
            connect(m_sketchStyle, &SketchInteractorStyle::sketchModified, this, [this]() { updateSketchDofUi(); });
        }
        if (m_sc) {
            connect(m_sc, &SketchConstraintController::sketchConstraintsChanged, this, [this](int) { updateSketchDofUi(); });
        }
        if (m_sf) {
            connect(m_sf, &SketchFabController::sketchGeometryUpdated, this, [this]() { updateSketchDofUi(); });
        }
        if (m_undo) {
            connect(m_undo, &QUndoStack::indexChanged, this, [this](int) { updateSketchDofUi(); });
        }
        connect(m_shell, &FusionShellController::themeDisplayUpdated, this, [this](const QString&) { syncThemeNow(); });
        m_sheetCtrl = installSheetMetalUi(m_mw, m_vtk, m_shell, m_doc, m_solid, m_tube, m_undo, m_ribbon, m_sidebar, m_statusBar, m_panelsMenu);
        if (m_sheetCtrl) connect(m_sheetCtrl, &SheetMetalController::assemblyUpdated, this, [this]() { scheduleSidebarSync(); });
        m_vtk->installEventFilter(this);
        qApp->installEventFilter(this);
    }

    void updateSketchDofUi()
    {
        if (!m_statusBar) return;
        auto* sk = m_ss ? m_ss->currentSketch() : nullptr;
        if (!sk) { m_statusBar->setSketchDofState(false, 0, false); return; }
        m_statusBar->setSketchDofState(true, sk->degreesOfFreedom(), !sk->conflictingConstraintIds().empty());
    }

    void syncThemeNow()
    {
        const bool dark = m_shell && m_shell->currentThemeDisplayName().contains(QLatin1String("Dark"), Qt::CaseInsensitive);
        const auto theme = dark ? TubeCAD::UI::FusionTheme::DarkSky : TubeCAD::UI::FusionTheme::PhotoBoothLight;
        if (m_header) m_header->setThemeDisplay(theme);
        if (m_headsUp) m_headsUp->setDarkTheme(dark);
        if (m_viewCtrl) m_viewCtrl->setDarkTheme(dark);
        if (m_sheetCtrl) m_sheetCtrl->setDarkTheme(dark);
        if (m_vtk) {
            if (auto* ruler = m_vtk->findChild<TubeCAD::UI::Instant3DRulerOverlay*>()) ruler->setDarkTheme(dark);
            if (auto* ptb = m_vtk->findChild<PlaneContextToolbar*>()) ptb->setDarkTheme(dark);
        }
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (!event) return QObject::eventFilter(watched, event);
        if (watched == m_vtk && event->type() == QEvent::MouseMove && m_statusBar && m_vtk->getRenderer()) {
            auto* me = static_cast<QMouseEvent*>(event);
            vtkRenderer* ren = m_vtk->getRenderer();
            const double dpr = m_vtk->devicePixelRatioF();
            ren->SetDisplayPoint(me->position().x() * dpr, (m_vtk->height() - me->position().y()) * dpr, 0.5);
            ren->DisplayToWorld();
            double w[4]{}; ren->GetWorldPoint(w);
            if (std::abs(w[3]) > 1e-9) m_statusBar->setCursorCoords(w[0] / w[3], w[1] / w[3], w[2] / w[3], true);
        } else if (event->type() == QEvent::MouseButtonPress) {
            const QPoint gp = static_cast<QMouseEvent*>(event)->globalPosition().toPoint();
            if (m_headsUp && m_headsUp->scanLensPopover() && m_headsUp->scanLensPopover()->isVisible()) {
                QWidget* pop = m_headsUp->scanLensPopover();
                if (!pop->rect().contains(pop->mapFromGlobal(gp)) && !m_headsUp->rect().contains(m_headsUp->mapFromGlobal(gp))) {
                    m_headsUp->hideScanLensPopover();
                }
            }
            if (m_finder && m_finder->isVisible() && !m_finder->rect().contains(m_finder->mapFromGlobal(gp))) {
                m_finder->hide();
            }
        }
        return QObject::eventFilter(watched, event);
    }

    QPointer<MainWindow> m_mw;
    QPointer<VTKViewerWidget> m_vtk;
    QPointer<FusionShellController> m_shell;
    QPointer<TubeCAD::Model::PartDocument> m_doc;
    QPointer<SketchSessionController> m_ss;
    QPointer<SketchConstraintController> m_sc;
    QPointer<SketchFabController> m_sf;
    QPointer<SolidToolController> m_solid;
    QPointer<TubeFrameController> m_tube;
    QPointer<ProjectPersistenceController> m_persist;
    QPointer<QUndoStack> m_undo;
    SketchInteractorStyle* m_sketchStyle = nullptr;
    QPointer<ViewAndShortcutController> m_viewCtrl;
    QPointer<ParametricHistoryController> m_historyCtrl;
    QPointer<CadEvaluateAndSketchPlaneController> m_evalCtrl;
    QPointer<DatumSelectionCoordinator> m_datumCoord;
    QPointer<TubeCAD::SpatialCopilotController> m_copilot;

    QPointer<QDockWidget> m_featureDock;
    QPointer<QDockWidget> m_rollCageDock;
    QPointer<QDockWidget> m_propsDock;
    QPointer<QDockWidget> m_tubeListDock;
    QPointer<QDockWidget> m_sidebarDock;

    QPointer<TubeCAD::UI::ModernHeaderBar> m_header;
    QPointer<TubeCAD::UI::CommandManagerBarV2> m_ribbon;
    QPointer<TubeCAD::UI::DualZoneSidebarPanel> m_sidebar;
    QPointer<TubeCAD::UI::HeadsUpViewPillV2> m_headsUp;
    QPointer<TubeCAD::UI::EngineeringStatusBarV2> m_statusBar;
    QPointer<TubeCAD::UI::CommandFinderPopup> m_finder;
    QPointer<QMenu> m_panelsMenu;
    QPointer<SheetMetalController> m_sheetCtrl;
    QTimer* m_syncTimer = nullptr;
};

} // namespace

void installModernShellV2(
    const MainWindowWorkbenchRefs& r,
    ViewAndShortcutController* viewCtrl,
    ParametricHistoryController* historyCtrl,
    CadEvaluateAndSketchPlaneController* evalCtrl,
    DatumSelectionCoordinator* datumCoord)
{
    if (!r.mainWindow || !r.vtkWidget || !r.fusionShell) return;
    new ModernShellCoordinator(r, viewCtrl, historyCtrl, evalCtrl, datumCoord);
}

} // namespace TubeCAD::AppShell
#else
namespace TubeCAD::AppShell {
void installModernShellV2(const MainWindowWorkbenchRefs&, ViewAndShortcutController*,
                          ParametricHistoryController*, CadEvaluateAndSketchPlaneController*,
                          DatumSelectionCoordinator*) {}
} // namespace TubeCAD::AppShell
#endif
