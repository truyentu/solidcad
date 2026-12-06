/**
 * @file DatumSelectionCoordinator.cpp
 * @brief Implements SolidWorks bidirectional selection/hover sync across 3D Viewport, SceneBrowser, and FeatureTree
 */

#include "DatumSelectionCoordinator.h"

#include "FusionShellController.h"
#include "PlaneContextToolbar.h"
#include "SketchSessionController.h"
#include "core/datum/DatumManager.h"
#include "ui/FeatureTreeWidget.h"
#include "viewer/DatumPointOverlay.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/SolidWorksViewportInteraction.h"
#include "viewer/VTKViewerWidget.h"

#include <QMenu>

#include <gp_Pnt.hxx>

#include <algorithm>

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Documents/PartDocument.h>
#endif
#ifdef TUBECAD_HAS_FUSION_SHELL
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#endif

DatumSelectionCoordinator::DatumSelectionCoordinator(Deps deps, QObject* parent)
    : QObject(parent)
    , m_deps(std::move(deps))
{
    SolidWorksViewportInteraction::Deps swDeps;
    swDeps.vtkWidget = m_deps.vtkWidget;
    swDeps.referencePlaneVisualizer = m_deps.referencePlaneVisualizer;
    swDeps.datumPointOverlay = m_deps.datumPointOverlay;
    swDeps.datumManager = m_deps.datumManager;
    swDeps.isWorkbenchToolActive = m_deps.isWorkbenchToolActive;
    swDeps.isSketchModeActive = m_deps.isSketchModeActive;
    swDeps.isPendingSketchPlane = [ss = m_deps.sketchSessionController]() {
        return ss && ss->isPendingPlaneSelection();
    };
    swDeps.planeNameProvider = [this](int planeId) { return planeDisplayName(planeId); };

    m_viewportInteraction = std::make_unique<SolidWorksViewportInteraction>(std::move(swDeps), this);
    if (m_deps.vtkWidget) {
        m_planeContextBar = std::make_unique<PlaneContextToolbar>(m_deps.vtkWidget);
        connect(m_planeContextBar.get(), &PlaneContextToolbar::sketchRequested, this, [this](int plId) {
            m_planeContextBar->dismiss();
            if (m_deps.sketchSessionController) m_deps.sketchSessionController->onPlaneDoubleClicked(plId);
        });
        connect(m_planeContextBar.get(), &PlaneContextToolbar::normalToRequested, this, [this](int plId) {
            if (m_deps.sketchSessionController) m_deps.sketchSessionController->onNormalToPlane(plId);
        });
        connect(m_planeContextBar.get(), &PlaneContextToolbar::sliceStlRequested, this, [this](int plId) {
            if (m_deps.onSliceStlOnPlaneRequested) m_deps.onSliceStlOnPlaneRequested(plId);
        });
        connect(m_planeContextBar.get(), &PlaneContextToolbar::hidePlaneRequested, this, [this](int plId) {
            m_planeContextBar->dismiss();
            togglePlaneVisibility(plId);
        });
    }
    wireBrowserSignals();
    wireViewportSignals();
    syncFeatureTreePlanes();
}

DatumSelectionCoordinator::~DatumSelectionCoordinator()
{
    m_planeContextBar.reset();
    m_viewportInteraction.reset();
}

int DatumSelectionCoordinator::browserIdToPlaneId(const QString& id)
{
    if (id == QLatin1String("datum_xy")) return -1;
    if (id == QLatin1String("datum_xz")) return -2;
    if (id == QLatin1String("datum_yz")) return -3;
    if (id.startsWith(QLatin1String("datum_ref_"))) {
        bool ok = false;
        const int parsed = id.mid(10).toInt(&ok);
        return ok ? parsed : 0;
    }
    return 0;
}

QString DatumSelectionCoordinator::planeIdToBrowserId(int planeId)
{
    if (planeId == -1) return QStringLiteral("datum_xy");
    if (planeId == -2) return QStringLiteral("datum_xz");
    if (planeId == -3) return QStringLiteral("datum_yz");
    if (planeId > 0) return QStringLiteral("datum_ref_%1").arg(planeId);
    return QString();
}

int DatumSelectionCoordinator::browserIdToPointId(const QString& id)
{
    if (!id.startsWith(QLatin1String("datum_point_"))) return -1;
    bool ok = false;
    const int parsed = id.mid(12).toInt(&ok);
    return ok ? parsed : -1;
}

int DatumSelectionCoordinator::browserIdToAxisId(const QString& id)
{
    if (!id.startsWith(QLatin1String("datum_axis_"))) return -1;
    bool ok = false;
    const int parsed = id.mid(11).toInt(&ok);
    return ok ? parsed : -1;
}

void DatumSelectionCoordinator::syncFeatureTreePlanes()
{
#ifdef TUBECAD_NEW_MODEL
    if (m_deps.featureTreeWidget && m_deps.partDocument) {
        m_deps.featureTreeWidget->syncReferencePlanes(m_deps.partDocument->referencePlanes());
    }
#endif
}

void DatumSelectionCoordinator::appendDatumsToBrowser()
{
    syncFeatureTreePlanes();
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (!m_deps.fusionShell) return;
    auto* browser = m_deps.fusionShell->sceneBrowser();
    if (!browser) return;
    using Cat = TubeCAD::UI::SceneBrowserPanel::Category;
    if (m_deps.datumPointOverlay) {
        for (const auto& pt : m_deps.datumPointOverlay->points()) {
            browser->addItem(Cat::ReferenceDatums, QStringLiteral("datum_point_%1").arg(pt.id), pt.name, pt.isVisible, false);
        }
    }
    if (m_deps.datumManager) {
        for (const auto& ax : m_deps.datumManager->axes()) {
            browser->addItem(Cat::ReferenceDatums, QStringLiteral("datum_axis_%1").arg(ax.id), ax.name, ax.isVisible, false);
        }
    }
#endif
}

int DatumSelectionCoordinator::addDatumAxis(const QString& name, const Eigen::Vector3d& origin,
                                            const Eigen::Vector3d& dir, double radiusMm, const QString& kind)
{
    if (!m_deps.datumManager) return -1;
    const Eigen::Vector3d unitDir = (dir.allFinite() && dir.squaredNorm() > 1e-12)
        ? dir.normalized() : Eigen::Vector3d::UnitZ();
    Eigen::Vector3d p1 = origin;
    Eigen::Vector3d p2 = origin + unitDir * std::clamp(radiusMm * 4.0, 30.0, 220.0);
    if (kind == QLatin1String("line")) {
        const double halfLen = std::clamp(radiusMm, 0.5, 2500.0);
        p1 = origin - unitDir * halfLen;
        p2 = origin + unitDir * halfLen;
    } else if (kind == QLatin1String("cylinder")) {
        const double halfLen = std::clamp(radiusMm * 2.5, 40.0, 260.0);
        p1 = origin - unitDir * halfLen;
        p2 = origin + unitDir * halfLen;
    } else if (kind == QLatin1String("sphere")) {
        const double halfLen = std::clamp(radiusMm, 10.0, 120.0);
        p1 = origin - Eigen::Vector3d::UnitZ() * halfLen;
        p2 = origin + Eigen::Vector3d::UnitZ() * halfLen;
    }
    const int id = m_deps.datumManager->createAxisFrom2Points(
        gp_Pnt(p1.x(), p1.y(), p1.z()), gp_Pnt(p2.x(), p2.y(), p2.z()), name);
    if (id < 0) return -1;
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) {
        m_deps.fusionShell->sceneBrowser()->addItem(
            TubeCAD::UI::SceneBrowserPanel::Category::ReferenceDatums,
            QStringLiteral("datum_axis_%1").arg(id), name, true, false);
    }
#endif
    emit statusMessage(tr("Datum created: %1").arg(name));
    return id;
}

void DatumSelectionCoordinator::removeDatumAxis(int datumId)
{
    if (datumId < 0) return;
    if (m_deps.datumPointOverlay) {
        if (m_deps.datumPointOverlay->selectedAxisId() == datumId) m_deps.datumPointOverlay->setSelectedAxis(-1);
        if (m_deps.datumPointOverlay->hoveredAxisId() == datumId) m_deps.datumPointOverlay->setHoveredAxis(-1);
    }
    if (m_deps.datumManager) m_deps.datumManager->removeAxis(datumId);
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) {
        m_deps.fusionShell->sceneBrowser()->removeItem(QStringLiteral("datum_axis_%1").arg(datumId));
    }
#endif
}

int DatumSelectionCoordinator::addDatumPoint(const QString& name, const Eigen::Vector3d& posWorld)
{
    if (!m_deps.datumPointOverlay) return -1;
    const int id = m_deps.datumPointOverlay->addPoint(name, posWorld);
    if (id < 0) return -1;
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) {
        m_deps.fusionShell->sceneBrowser()->addItem(
            TubeCAD::UI::SceneBrowserPanel::Category::ReferenceDatums,
            QStringLiteral("datum_point_%1").arg(id), name, true, false);
    }
#endif
    emit statusMessage(tr("Datum point created: %1").arg(name));
    return id;
}

void DatumSelectionCoordinator::removeDatumPoint(int pointId)
{
    if (pointId < 0) return;
    if (m_deps.datumPointOverlay) m_deps.datumPointOverlay->removePoint(pointId);
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) {
        m_deps.fusionShell->sceneBrowser()->removeItem(QStringLiteral("datum_point_%1").arg(pointId));
    }
#endif
}

void DatumSelectionCoordinator::clearAllSelections()
{
    if (m_planeContextBar) m_planeContextBar->dismiss();
    if (m_viewportInteraction) m_viewportInteraction->clearAllSelectionAndHover();
#ifdef TUBECAD_NEW_MODEL
    if (m_deps.featureTreeWidget) m_deps.featureTreeWidget->clearTreeSelection();
#endif
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) m_deps.fusionShell->sceneBrowser()->selectItemById(QString());
#endif
    emit planeSelectionChanged(0);
}

void DatumSelectionCoordinator::dismissPlaneToolbarOnly()
{
    if (m_planeContextBar) m_planeContextBar->dismiss();
}

void DatumSelectionCoordinator::selectPlaneById(int planeId)
{
    if (planeId != 0) activatePlaneContextSelection(planeId);
}

void DatumSelectionCoordinator::selectPlaneByName(const QString& planeName)
{
#ifdef TUBECAD_NEW_MODEL
    if (!m_deps.partDocument || planeName.isEmpty()) return;
    if (const auto* rp = m_deps.partDocument->referencePlaneByName(planeName)) activatePlaneContextSelection(rp->id);
#else
    Q_UNUSED(planeName);
#endif
}

void DatumSelectionCoordinator::activatePlaneContextSelection(int planeId)
{
    if (planeId == 0) return;
    if (m_deps.datumPointOverlay) { m_deps.datumPointOverlay->setSelectedPoint(-1); m_deps.datumPointOverlay->setSelectedAxis(-1); }
#ifdef TUBECAD_NEW_MODEL
    if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->setSelectedPlane(planeId);
    if (m_deps.featureTreeWidget) m_deps.featureTreeWidget->selectPlaneItem(planeId);
#endif
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) m_deps.fusionShell->sceneBrowser()->selectItemById(planeIdToBrowserId(planeId));
#endif
    const QString name = planeDisplayName(planeId);
    const bool busy = (m_deps.isWorkbenchToolActive && m_deps.isWorkbenchToolActive()) || (m_deps.isSketchModeActive && m_deps.isSketchModeActive());
    if (m_planeContextBar) { if (!busy) m_planeContextBar->showForPlane(planeId, name); else m_planeContextBar->dismiss(); }
    emit planeSelectionChanged(planeId);
    emit statusMessage(tr("Selected %1 — use floating bar [Sketch / Normal To / Slice STL], double-click, or right-click").arg(name));
}

QString DatumSelectionCoordinator::planeDisplayName(int planeId) const
{
#ifdef TUBECAD_NEW_MODEL
    if (m_deps.partDocument) {
        if (const auto* rp = m_deps.partDocument->referencePlane(planeId)) return rp->name;
    }
#endif
    if (planeId == -1) return QStringLiteral("Front Plane");
    if (planeId == -2) return QStringLiteral("Top Plane");
    if (planeId == -3) return QStringLiteral("Right Plane");
    return QStringLiteral("Plane");
}

void DatumSelectionCoordinator::wireBrowserSignals()
{
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_deps.fusionShell) {
        if (auto* browser = m_deps.fusionShell->sceneBrowser()) {
            connect(browser, &TubeCAD::UI::SceneBrowserPanel::itemSelected,
                    this, &DatumSelectionCoordinator::onBrowserItemSelected);
            connect(browser, &TubeCAD::UI::SceneBrowserPanel::itemHovered,
                    this, &DatumSelectionCoordinator::onBrowserItemHovered);
            connect(browser, &TubeCAD::UI::SceneBrowserPanel::itemDoubleClicked,
                    this, &DatumSelectionCoordinator::onBrowserItemDoubleClicked);
            connect(browser, &TubeCAD::UI::SceneBrowserPanel::itemContextMenuRequested,
                    this, &DatumSelectionCoordinator::onBrowserContextMenuRequested);
        }
        connect(m_deps.fusionShell.data(), &FusionShellController::datumItemVisibilityRequested,
                this, &DatumSelectionCoordinator::handleDatumVisibilityToggled);
    }
#endif
#ifdef TUBECAD_NEW_MODEL
    if (m_deps.featureTreeWidget) {
        connect(m_deps.featureTreeWidget.data(), &FeatureTreeWidget::planeSelected, this, [this](int planeId) {
            if (m_deps.sketchSessionController && m_deps.sketchSessionController->isPendingPlaneSelection()) m_deps.sketchSessionController->onPlaneSelected(planeId);
            else if (m_deps.onDatumPlanePickedForActiveTool && m_deps.onDatumPlanePickedForActiveTool(planeId, planeDisplayName(planeId))) return;
            else activatePlaneContextSelection(planeId);
        });
        connect(m_deps.featureTreeWidget.data(), &FeatureTreeWidget::planeNormalToRequested, this, [this](int plId) {
            if (m_deps.sketchSessionController) m_deps.sketchSessionController->onNormalToPlane(plId);
        });
        connect(m_deps.featureTreeWidget.data(), &FeatureTreeWidget::planeToggleVisibilityRequested, this, &DatumSelectionCoordinator::togglePlaneVisibility);
    }
#endif
}

void DatumSelectionCoordinator::wireViewportSignals()
{
    if (!m_viewportInteraction) return;
    auto* sw = m_viewportInteraction.get();

    connect(sw, &SolidWorksViewportInteraction::planeClicked, this, [this](int planeId) {
        if (m_deps.sketchSessionController && m_deps.sketchSessionController->isPendingPlaneSelection()) {
            if (m_planeContextBar) m_planeContextBar->dismiss();
            m_deps.sketchSessionController->onPlaneSelected(planeId);
        } else if (m_deps.onDatumPlanePickedForActiveTool && m_deps.onDatumPlanePickedForActiveTool(planeId, planeDisplayName(planeId))) {
            return;
        } else {
            activatePlaneContextSelection(planeId);
        }
    });
    connect(sw, &SolidWorksViewportInteraction::planeDoubleClicked, this, [this](int planeId) {
        if (m_planeContextBar) m_planeContextBar->dismiss();
        if (m_deps.sketchSessionController) m_deps.sketchSessionController->onPlaneDoubleClicked(planeId);
    });
    connect(sw, &SolidWorksViewportInteraction::planePickedForSketch, this, [this](int planeId) {
        if (m_planeContextBar) m_planeContextBar->dismiss();
        if (m_deps.sketchSessionController) m_deps.sketchSessionController->onPlaneSelected(planeId);
    });
    connect(sw, &SolidWorksViewportInteraction::normalToPlaneRequested, this, [this](int planeId) {
        if (m_deps.sketchSessionController) m_deps.sketchSessionController->onNormalToPlane(planeId);
    });
    connect(sw, &SolidWorksViewportInteraction::togglePlaneVisibilityRequested,
            this, &DatumSelectionCoordinator::togglePlaneVisibility);
    connect(sw, &SolidWorksViewportInteraction::solidFaceSketchRequested, this, [this](int vx, int vy) {
        if (m_planeContextBar) m_planeContextBar->dismiss();
        if (m_deps.sketchSessionController) m_deps.sketchSessionController->onSketchSolidFaceDirect(vx, vy);
    });
    connect(sw, &SolidWorksViewportInteraction::normalToSolidFaceRequested, this, [this](int vx, int vy) {
        if (m_deps.sketchSessionController) m_deps.sketchSessionController->onNormalToSolidFace(vx, vy);
    });

    connect(sw, &SolidWorksViewportInteraction::pointClicked, this, [this](int pointId) {
        if (m_planeContextBar) m_planeContextBar->dismiss();
#ifdef TUBECAD_HAS_FUSION_SHELL
        if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) m_deps.fusionShell->sceneBrowser()->selectItemById(QStringLiteral("datum_point_%1").arg(pointId));
#endif
        if (m_deps.datumPointOverlay) {
            if (const auto* pt = m_deps.datumPointOverlay->point(pointId))
                emit statusMessage(tr("Selected %1 (%2, %3, %4 mm)").arg(pt->name).arg(pt->position.x(), 0, 'f', 2).arg(pt->position.y(), 0, 'f', 2).arg(pt->position.z(), 0, 'f', 2));
        }
    });
    connect(sw, &SolidWorksViewportInteraction::togglePointVisibilityRequested, this, &DatumSelectionCoordinator::togglePointVisibility);
    connect(sw, &SolidWorksViewportInteraction::axisClicked, this, [this](int axisId) {
        if (m_planeContextBar) m_planeContextBar->dismiss();
#ifdef TUBECAD_HAS_FUSION_SHELL
        if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) m_deps.fusionShell->sceneBrowser()->selectItemById(QStringLiteral("datum_axis_%1").arg(axisId));
#endif
        if (m_deps.datumManager) { if (const auto* ax = m_deps.datumManager->getAxis(axisId)) emit statusMessage(tr("Selected Datum Line/Axis: %1").arg(ax->name)); }
    });
    connect(sw, &SolidWorksViewportInteraction::toggleAxisVisibilityRequested, this, &DatumSelectionCoordinator::toggleAxisVisibility);

    connect(sw, &SolidWorksViewportInteraction::solidBodyClicked, this, &DatumSelectionCoordinator::viewportSolidBodyClicked);
    connect(sw, &SolidWorksViewportInteraction::selectOtherRequested, this, &DatumSelectionCoordinator::viewportSelectOtherRequested);
    connect(sw, &SolidWorksViewportInteraction::emptySpaceClicked, this, [this]() { clearAllSelections(); });
    connect(sw, &SolidWorksViewportInteraction::statusHint, this, &DatumSelectionCoordinator::statusMessage);
}

void DatumSelectionCoordinator::onBrowserItemSelected(const QString& id)
{
    if (id.isEmpty()) { clearAllSelections(); return; }
    const int planeId = browserIdToPlaneId(id);
    if (planeId != 0) {
#ifdef TUBECAD_NEW_MODEL
        if (m_deps.sketchSessionController && m_deps.sketchSessionController->isPendingPlaneSelection()) {
            if (m_planeContextBar) m_planeContextBar->dismiss();
            m_deps.sketchSessionController->onPlaneSelected(planeId);
            return;
        }
#endif
        if (m_deps.onDatumPlanePickedForActiveTool && m_deps.onDatumPlanePickedForActiveTool(planeId, planeDisplayName(planeId))) return;
        activatePlaneContextSelection(planeId);
        return;
    }
    if (m_planeContextBar) m_planeContextBar->dismiss();
    emit planeSelectionChanged(0);
    if (id.startsWith(QLatin1String("sketch_"))) {
        bool ok = false; const int skId = id.mid(7).toInt(&ok);
        if (ok) emit sketchBrowserSelected(skId);
        return;
    }
    if (id.startsWith(QLatin1String("feature_"))) {
        bool ok = false; const int fId = id.mid(8).toInt(&ok);
        if (ok) emit solidOrFeatureBrowserSelected(fId, -1);
        return;
    }
    if (id.startsWith(QLatin1String("body_"))) {
        bool ok = false; const int bId = id.mid(5).toInt(&ok);
        if (ok) emit solidOrFeatureBrowserSelected(-1, bId);
        return;
    }
    const int ptId = browserIdToPointId(id);
    if (ptId >= 0) {
#ifdef TUBECAD_NEW_MODEL
        if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->clearSelection();
#endif
        if (m_deps.datumPointOverlay) {
            m_deps.datumPointOverlay->setSelectedAxis(-1);
            m_deps.datumPointOverlay->setSelectedPoint(ptId);
            if (const auto* pt = m_deps.datumPointOverlay->point(ptId)) {
                if (m_deps.onDatumPointPickedForActiveTool && m_deps.onDatumPointPickedForActiveTool(pt->name, pt->position)) return;
                emit statusMessage(tr("Selected %1 (%2, %3, %4 mm)").arg(pt->name).arg(pt->position.x(), 0, 'f', 2).arg(pt->position.y(), 0, 'f', 2).arg(pt->position.z(), 0, 'f', 2));
            }
        }
        return;
    }
    const int axId = browserIdToAxisId(id);
    if (axId >= 0) {
#ifdef TUBECAD_NEW_MODEL
        if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->clearSelection();
#endif
        if (m_deps.datumPointOverlay) { m_deps.datumPointOverlay->setSelectedPoint(-1); m_deps.datumPointOverlay->setSelectedAxis(axId); }
        if (m_deps.datumManager) {
            if (const auto* ax = m_deps.datumManager->getAxis(axId)) {
                const Eigen::Vector3d p1(ax->point1.X(), ax->point1.Y(), ax->point1.Z()), p2(ax->point2.X(), ax->point2.Y(), ax->point2.Z());
                if (m_deps.onDatumAxisPickedForActiveTool && m_deps.onDatumAxisPickedForActiveTool(ax->name, p1, p2)) return;
                emit statusMessage(tr("Selected Datum Line/Axis: %1").arg(ax->name));
            }
        }
    }
}

void DatumSelectionCoordinator::onBrowserItemHovered(const QString& id)
{
    const int planeId = browserIdToPlaneId(id), ptId = browserIdToPointId(id), axId = browserIdToAxisId(id);
#ifdef TUBECAD_NEW_MODEL
    if (m_deps.referencePlaneVisualizer) m_deps.referencePlaneVisualizer->setHoveredPlane(planeId);
#endif
    if (m_deps.datumPointOverlay) { m_deps.datumPointOverlay->setHoveredPoint(ptId); m_deps.datumPointOverlay->setHoveredAxis(axId); }
}

void DatumSelectionCoordinator::onBrowserItemDoubleClicked(const QString& id)
{
#ifdef TUBECAD_NEW_MODEL
    const int planeId = browserIdToPlaneId(id);
    if (planeId != 0 && m_deps.sketchSessionController) { m_deps.sketchSessionController->onPlaneDoubleClicked(planeId); return; }
    if (id.startsWith(QLatin1String("sketch_")) && m_deps.partDocument && m_deps.sketchSessionController) {
        bool ok = false; const int sketchId = id.mid(7).toInt(&ok);
        if (ok) { if (auto* sk = m_deps.partDocument->sketch(sketchId)) m_deps.sketchSessionController->onEditSketch(sk); }
    }
#else
    Q_UNUSED(id);
#endif
}

void DatumSelectionCoordinator::onBrowserContextMenuRequested(const QString& id, const QPoint& globalPos)
{
    const int planeId = browserIdToPlaneId(id), ptId = browserIdToPointId(id), axId = browserIdToAxisId(id);
    if (planeId == 0 && ptId < 0 && axId < 0) return;
    QMenu menu;
    if (planeId != 0) {
        const QString name = planeDisplayName(planeId);
        menu.addAction(tr("New Sketch on %1").arg(name), this, [this, planeId]() { if (m_deps.sketchSessionController) m_deps.sketchSessionController->onPlaneDoubleClicked(planeId); });
        menu.addAction(tr("Normal To %1").arg(name), this, [this, planeId]() { if (m_deps.sketchSessionController) m_deps.sketchSessionController->onNormalToPlane(planeId); });
        menu.addAction(tr("Hide / Show %1").arg(name), this, [this, planeId]() { togglePlaneVisibility(planeId); });
    } else if (ptId >= 0) {
        menu.addAction(tr("Hide / Show Datum Point"), this, [this, ptId]() { togglePointVisibility(ptId); });
    } else if (axId >= 0) {
        menu.addAction(tr("Hide / Show Datum Line / Axis"), this, [this, axId]() { toggleAxisVisibility(axId); });
    }
    menu.exec(globalPos);
}

void DatumSelectionCoordinator::handleDatumVisibilityToggled(const QString& browserId, bool visible)
{
    const int planeId = browserIdToPlaneId(browserId);
    if (planeId != 0) {
#ifdef TUBECAD_NEW_MODEL
        if (m_deps.referencePlaneVisualizer) {
            if (visible) m_deps.referencePlaneVisualizer->setVisible(true);
            m_deps.referencePlaneVisualizer->setPlaneVisible(planeId, visible);
        }
#endif
        emit statusMessage(tr("%1 %2").arg(planeDisplayName(planeId), visible ? tr("visible") : tr("hidden")));
        return;
    }
    if (const int ptId = browserIdToPointId(browserId); ptId >= 0 && m_deps.datumPointOverlay) {
        m_deps.datumPointOverlay->setPointVisible(ptId, visible);
        emit statusMessage(visible ? tr("Datum point visible") : tr("Datum point hidden"));
        return;
    }
    if (const int axId = browserIdToAxisId(browserId); axId >= 0 && m_deps.datumManager) {
        m_deps.datumManager->setAxisVisible(axId, visible);
        emit statusMessage(visible ? tr("Datum line/axis visible") : tr("Datum line/axis hidden"));
    }
}

void DatumSelectionCoordinator::togglePlaneVisibility(int planeId)
{
#ifdef TUBECAD_NEW_MODEL
    const auto* rp = m_deps.partDocument ? m_deps.partDocument->referencePlane(planeId) : nullptr;
    if (!rp) return;
    const bool next = !rp->isVisible;
    handleDatumVisibilityToggled(planeIdToBrowserId(planeId), next);
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) m_deps.fusionShell->sceneBrowser()->setItemVisible(planeIdToBrowserId(planeId), next);
#endif
#else
    Q_UNUSED(planeId);
#endif
}

void DatumSelectionCoordinator::togglePointVisibility(int pointId)
{
    const auto* pt = m_deps.datumPointOverlay ? m_deps.datumPointOverlay->point(pointId) : nullptr;
    if (!pt) return;
    const bool next = !pt->isVisible;
    const QString bid = QStringLiteral("datum_point_%1").arg(pointId);
    handleDatumVisibilityToggled(bid, next);
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) m_deps.fusionShell->sceneBrowser()->setItemVisible(bid, next);
#endif
}

void DatumSelectionCoordinator::toggleAxisVisibility(int axisId)
{
    const auto* ax = m_deps.datumManager ? m_deps.datumManager->getAxis(axisId) : nullptr;
    if (!ax) return;
    const bool next = !ax->isVisible;
    const QString bid = QStringLiteral("datum_axis_%1").arg(axisId);
    handleDatumVisibilityToggled(bid, next);
#ifdef TUBECAD_HAS_FUSION_SHELL
    if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) m_deps.fusionShell->sceneBrowser()->setItemVisible(bid, next);
#endif
}
