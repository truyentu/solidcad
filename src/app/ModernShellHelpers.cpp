// src/app/ModernShellHelpers.cpp
#include "ModernShellHelpers.h"

#include "DatumSelectionCoordinator.h"
#include "SheetMetalRibbonSpecs.h"
#include "SurfaceRibbonSpecs.h"
#include "viewer/VTKViewerWidget.h"

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Documents/PartHistoryOps.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/UI/Shell/DualZoneSidebarPanel.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>

#include <QAction>
#include <QLayout>
#include <QMainWindow>
#include <QSizePolicy>
#include <QToolBar>
#include <QTreeWidgetItem>

#include <vtkActor.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>

#include <set>

namespace TubeCAD::AppShell {

namespace {

QString featureIconForType(const QString& typeName)
{
    const QString t = typeName.toLower();
    if (t.contains(QLatin1String("cut"))) return QStringLiteral("cut_extrude");
    if (t.contains(QLatin1String("revolve"))) return QStringLiteral("revolve");
    if (t.contains(QLatin1String("fillet"))) return QStringLiteral("fillet");
    if (t.contains(QLatin1String("chamfer"))) return QStringLiteral("chamfer");
    if (t.contains(QLatin1String("hole"))) return QStringLiteral("hole_wizard");
    if (t.contains(QLatin1String("shell"))) return QStringLiteral("shell");
    if (t.contains(QLatin1String("sweep"))) return QStringLiteral("sweep");
    if (t.contains(QLatin1String("loft"))) return QStringLiteral("loft");
    if (t.contains(QLatin1String("rib"))) return QStringLiteral("rib");
    if (t.contains(QLatin1String("pattern")) || t.contains(QLatin1String("mirror"))) return QStringLiteral("pattern_3d");
    if (t.contains(QLatin1String("tube"))) return QStringLiteral("tube_route");
    if (t.contains(QLatin1String("subd"))) return QStringLiteral("sf_subd_start");
    if (t.contains(QLatin1String("surfacetrim")) || t.contains(QLatin1String("splitpanel"))) return QStringLiteral("sf_trim_split");
    if (t.contains(QLatin1String("sheet")) || t.contains(QLatin1String("flange"))) return QStringLiteral("sm_base_flange");
    return QStringLiteral("extrude");
}

} // namespace

QToolBar* attachModernShellToolBar(QMainWindow* mw, Qt::ToolBarArea area,
                                   const QString& objName, QWidget* content)
{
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
    return bar;
}

std::vector<TubeCAD::UI::FinderCommandItem> buildFinderCommandItems(
    const std::vector<TubeCAD::UI::RibbonCommandItemSpec>& specs)
{
    std::vector<TubeCAD::UI::FinderCommandItem> items;
    for (const auto& s : specs) {
        QString cleanLbl = s.label;
        cleanLbl.replace(QLatin1Char('\n'), QLatin1Char(' '));
        const QString tabName = TubeCAD::UI::CommandManagerBarV2::domainTabLabel(s.tab);
        items.push_back({s.id, cleanLbl, tabName, s.iconName, QString(), s.tooltip});
        for (const auto& sub : s.subActions) {
            if (sub.id == s.id) continue;
            items.push_back({sub.id, sub.label, tabName, sub.iconName, QString(), sub.tooltip});
        }
    }
    appendSheetMetalPhase2FinderItems(items);
    appendSurfaceWave2FinderItems(items);
    return items;
}

void syncDualZoneSidebarFromDocument(
    TubeCAD::UI::DualZoneSidebarPanel* sidebar,
    TubeCAD::Model::PartDocument* doc,
    TubeCAD::UI::SceneBrowserPanel* legacyBrowser,
    const std::vector<TubeCAD::UI::SidebarHistoryEntry>& extraHistory)
{
    if (!sidebar || !doc) return;

    std::vector<TubeCAD::UI::SidebarHistoryEntry> originDatums;
    originDatums.push_back({QStringLiteral("origin"), QStringLiteral("Origin (0, 0, 0)"),
        QStringLiteral("align_321"), QString(), QStringLiteral("datum"), false, false, false, {}});
    for (const auto& rp : doc->referencePlanes()) {
        const QString id = DatumSelectionCoordinator::planeIdToBrowserId(rp.id);
        originDatums.push_back({id, rp.name, QStringLiteral("construct_plane"), QString(),
            QStringLiteral("datum"), !rp.isVisible, false, false, {}});
    }
    sidebar->setOriginDatums(originDatums);

    std::set<int> consumedSketches;
    std::vector<TubeCAD::UI::SidebarHistoryEntry> entries;
    const auto feats = doc->features();
    for (const auto* f : feats) {
        if (!f) continue;
        TubeCAD::UI::SidebarHistoryEntry fe;
        fe.id = QStringLiteral("feature_%1").arg(f->id());
        fe.label = f->name();
        fe.iconName = featureIconForType(f->typeName());
        fe.kindTag = QStringLiteral("feature");
        fe.suppressed = f->isSuppressed();
        fe.hasError = !f->isValid() && !f->isSuppressed();
        fe.rolledBack = doc->isFeatureRolledBack(f->id());
        for (int pid : TubeCAD::Model::PartHistoryOps::directParentsOf(*doc, f->id())) {
            if (auto* sk = doc->sketch(pid)) {
                consumedSketches.insert(pid);
                const int dof = sk->degreesOfFreedom();
                fe.children.push_back({QStringLiteral("sketch_%1").arg(pid), sk->name(), QStringLiteral("sketch_new"),
                    dof <= 0 ? QStringLiteral("Full") : QStringLiteral("%1 DOF").arg(dof), QStringLiteral("sketch"),
                    false, !sk->conflictingConstraintIds().empty(), fe.rolledBack, {}});
            }
        }
        entries.push_back(std::move(fe));
    }
    for (const auto* sk : doc->sketches()) {
        if (!sk || consumedSketches.count(sk->id()) > 0) continue;
        const int dof = sk->degreesOfFreedom();
        entries.push_back({QStringLiteral("sketch_%1").arg(sk->id()), sk->name(), QStringLiteral("sketch_new"),
            dof <= 0 ? QStringLiteral("Full") : QStringLiteral("%1 DOF").arg(dof), QStringLiteral("sketch"),
            false, !sk->conflictingConstraintIds().empty(), false, {}});
    }
    for (const auto& eh : extraHistory) entries.push_back(eh);
    sidebar->setHistoryEntries(entries);
    sidebar->setRollbackPosition(doc->rollbackIndex(), static_cast<int>(feats.size()));

    std::set<QString> surfaceShellEntityIds;
    sidebar->clearEntityFolder(TubeCAD::UI::DualZoneSidebarPanel::EntityFolder::SurfaceBodies);
    for (const auto& body : doc->bodyRegistry().activeBodies()) {
        if (body.kind == TubeCAD::Model::BodyKind::SurfaceShell) {
            const QString bid = QStringLiteral("body_%1").arg(body.bodyId);
            surfaceShellEntityIds.insert(bid);
            const QString badge = (body.panelUid > 0)
                ? QStringLiteral("Shell · Panel #%1").arg(body.panelUid)
                : QStringLiteral("Open Shell");
            sidebar->upsertEntity(
                TubeCAD::UI::DualZoneSidebarPanel::EntityFolder::SurfaceBodies,
                bid, body.name, badge, true, false, false);
        }
    }

    if (legacyBrowser) {
        auto mirrorFolder = [&](TubeCAD::UI::SceneBrowserPanel::Category srcCat,
                                TubeCAD::UI::DualZoneSidebarPanel::EntityFolder dstFolder) {
            sidebar->clearEntityFolder(dstFolder);
            if (QTreeWidgetItem* root = legacyBrowser->categoryRoot(srcCat)) {
                for (int i = 0; i < root->childCount(); ++i) {
                    QTreeWidgetItem* ch = root->child(i);
                    const QString id = ch->data(0, Qt::UserRole + 1).toString();
                    if (dstFolder == TubeCAD::UI::DualZoneSidebarPanel::EntityFolder::SolidBodies &&
                        surfaceShellEntityIds.count(id) > 0) {
                        continue;
                    }
                    const bool vis = (ch->checkState(1) == Qt::Checked);
                    const bool lck = (ch->checkState(2) == Qt::Checked);
                    QString label = ch->text(0);
                    QString badge;
                    if (dstFolder == TubeCAD::UI::DualZoneSidebarPanel::EntityFolder::TubeCutList) {
                        const int sep = label.indexOf(QLatin1String(" | "));
                        if (sep > 0) {
                            badge = label.mid(sep + 3).trimmed();
                            label = label.left(sep).trimmed();
                        }
                    }
                    const bool hasErr = label.contains(QLatin1String("[Clamp!]")) || badge.contains(QLatin1String("Clamp!"));
                    sidebar->upsertEntity(dstFolder, id, label, badge, vis, lck, hasErr);
                }
            }
        };
        mirrorFolder(TubeCAD::UI::SceneBrowserPanel::Category::Scans,
                     TubeCAD::UI::DualZoneSidebarPanel::EntityFolder::Scans);
        mirrorFolder(TubeCAD::UI::SceneBrowserPanel::Category::SolidBodies,
                     TubeCAD::UI::DualZoneSidebarPanel::EntityFolder::SolidBodies);
        mirrorFolder(TubeCAD::UI::SceneBrowserPanel::Category::RollCageTubes,
                     TubeCAD::UI::DualZoneSidebarPanel::EntityFolder::TubeCutList);
        sidebar->setDfmStatus(legacyBrowser->dfmStatusText(), legacyBrowser->dfmStatusSeverity());
    }
}

void applyViewportDisplayStyle(VTKViewerWidget* vtk, TubeCAD::UI::DisplayStyleMode mode)
{
    if (!vtk) return;
    const bool xray = (mode == TubeCAD::UI::DisplayStyleMode::XRay);
    vtk->setXRayMode(xray);
    if (vtkActor* solid = vtk->featureShapeActor()) {
        vtkProperty* prop = solid->GetProperty();
        if (mode == TubeCAD::UI::DisplayStyleMode::Wireframe) {
            prop->SetRepresentationToWireframe(); prop->SetOpacity(1.0);
        } else if (mode == TubeCAD::UI::DisplayStyleMode::Shaded) {
            prop->SetRepresentationToSurface(); prop->EdgeVisibilityOff(); prop->SetOpacity(1.0);
        } else if (xray) {
            prop->SetRepresentationToSurface(); prop->EdgeVisibilityOn(); prop->SetOpacity(0.45);
        } else {
            prop->SetRepresentationToSurface(); prop->EdgeVisibilityOn(); prop->SetOpacity(1.0);
        }
    }
    if (vtk->renderWindow()) vtk->renderWindow()->Render();
}

} // namespace TubeCAD::AppShell
#endif
