// src/app/ViewAndShortcutPopups.cpp
// Implements [S] Shortcut Bar, [D] Confirm Pill, Confirmation Corner, Named Views & Breadcrumbs for ViewAndShortcutController.
#include "ViewAndShortcutController.h"

#include "FusionRibbonSpecs.h"
#include "FusionShellController.h"
#include "MainWindow.h"
#include "SketchSessionController.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Documents/PartHistoryOps.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Shell/WorkflowRibbonBar.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TubeCAD/UI/Widgets/SolidWorksHudWidgets.h>

#include <QCursor>
#include <QHash>
#include <QInputDialog>
#include <QLineEdit>
#include <QSet>
#include <QSettings>

#include <vtkCamera.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

namespace {
QString bilingualKeywordsForCommand(const QString& id, const QString& tooltip)
{
    static const QHash<QString, QString> kVi = {
        {QStringLiteral("part.extrude"), QStringLiteral("dun khoi boss extrude")},
        {QStringLiteral("part.cut_extrude"), QStringLiteral("cat khoet lo cut")},
        {QStringLiteral("part.revolve"), QStringLiteral("xoay tron xoay revolve")},
        {QStringLiteral("part.rib"), QStringLiteral("gan tang cung rib web")},
        {QStringLiteral("part.sweep"), QStringLiteral("quet doc duong dan sweep")},
        {QStringLiteral("part.loft"), QStringLiteral("noi chuyen tiep loft")},
        {QStringLiteral("part.fillet"), QStringLiteral("bo tron canh r fillet")},
        {QStringLiteral("part.chamfer"), QStringLiteral("vat mep vat goc chamfer")},
        {QStringLiteral("part.hole_wizard"), QStringLiteral("khoan lo ren bulong m6 m8 m10 hole")},
        {QStringLiteral("part.shell"), QStringLiteral("lam rong vo mong shell")},
        {QStringLiteral("part.offset_face"), QStringLiteral("day keo mat offset face")},
        {QStringLiteral("part.split_body"), QStringLiteral("tach chia doi khoi split")},
        {QStringLiteral("part.pattern_3d"), QStringLiteral("doi xung mang nhan ban mirror pattern")},
        {QStringLiteral("part.new_sketch"), QStringLiteral("ve phac thao 2d sketch")},
        {QStringLiteral("datum.fit_plane"), QStringLiteral("khop mat phang stl fit plane")},
        {QStringLiteral("datum.construct_plane"), QStringLiteral("tao mat phang nghieng 3 diem plane")},
        {QStringLiteral("datum.fit_cylinder"), QStringLiteral("khop truc ong hinh tru cylinder")},
        {QStringLiteral("datum.live_slice"), QStringLiteral("cat lat stl live slice")},
        {QStringLiteral("eval.section_3d"), QStringLiteral("mat cat 3d section view")},
        {QStringLiteral("eval.mass_props"), QStringLiteral("khoi luong trong tam the tich mass com")},
        {QStringLiteral("sketch.line"), QStringLiteral("doan thang duong thang line")},
        {QStringLiteral("sketch.centerline"), QStringLiteral("duong tam truc net dut centerline")},
        {QStringLiteral("sketch.center_rect"), QStringLiteral("hinh chu nhat tam center rectangle")},
        {QStringLiteral("sketch.rect_flyout"), QStringLiteral("hinh chu nhat rectangle")},
        {QStringLiteral("sketch.circle"), QStringLiteral("duong tron hinh tron circle")},
        {QStringLiteral("sketch.slot"), QStringLiteral("ranh then hat dau slot")},
        {QStringLiteral("sketch.polygon"), QStringLiteral("da giac luc giac đai oc polygon")},
        {QStringLiteral("sketch.power_trim"), QStringLiteral("cat tia keo dai trim extend")},
        {QStringLiteral("sketch.dim"), QStringLiteral("kich thuoc rang buoc dimension")},
        {QStringLiteral("sketch.convert_entities"), QStringLiteral("chieu canh 3d project convert")},
        {QStringLiteral("sketch.intersection_curve"), QStringLiteral("giao tuyen cat ong intersect")},
        {QStringLiteral("tube.bent_tube"), QStringLiteral("ong uon cnc bent tube")},
        {QStringLiteral("tube.quick_notch"), QStringLiteral("ngam ong cat giao tuyen notch")},
        {QStringLiteral("tube.end_cap"), QStringLiteral("nap bit dau ong end cap")}
    };
    return tooltip + QLatin1Char(' ') + kVi.value(id);
}
} // namespace

void ViewAndShortcutController::handleConfirmAction()
{
    if (m_fusionShell && m_fusionShell->floatingCommandCard() && m_fusionShell->floatingCommandCard()->isVisible()) {
        emit m_fusionShell->floatingCommandCard()->commitRequested();
    } else if (m_sketchSession && m_sketchSession->currentSketch()) {
        m_sketchSession->onCloseSketch();
    }
    syncConfirmationCorner();
}

void ViewAndShortcutController::handleCancelAction()
{
    if (m_fusionShell && m_fusionShell->floatingCommandCard() && m_fusionShell->floatingCommandCard()->isVisible()) {
        emit m_fusionShell->floatingCommandCard()->cancelRequested();
    } else if (m_sketchSession && m_sketchSession->currentSketch()) {
        m_sketchSession->onCancelAndDiscardSketch();
    } else if (m_mainWindow) {
        m_mainWindow->onEscapePressed();
    }
    syncConfirmationCorner();
}

void ViewAndShortcutController::syncConfirmationCorner()
{
    if (!m_confirmCorner || !m_vtkWidget) return;
    if (m_fusionShell && m_fusionShell->floatingCommandCard() && m_fusionShell->floatingCommandCard()->isVisible()) {
        auto* card = m_fusionShell->floatingCommandCard();
        if (m_breadcrumbBar) m_breadcrumbBar->hide();
        // Zero-Triple-Checkmark rule: expanded compact card already has single header [✓ | ✕].
        // Show top-right ConfirmationCorner only when card is collapsed or in legacy non-compact mode.
        if (card->isModernCompactMode() && !card->isCollapsed()) {
            m_confirmCorner->updateState(false, QString(), false, QString());
        } else {
            m_confirmCorner->updateState(true, QStringLiteral("\u2713 OK"), card->isCommitEnabled(),
                                         tr("Complete required inputs on the Command Card first"));
        }
    } else if (m_sketchSession && m_sketchSession->currentSketch()) {
        m_confirmCorner->updateState(true, QStringLiteral("\u2713 Sketch"), true, QString());
    } else {
        m_confirmCorner->updateState(false, QString(), false, QString());
    }
    if (m_fusionShell && m_fusionShell->viewportHud() && !m_fusionShell->viewportHud()->isHidden()) {
        m_fusionShell->viewportHud()->repositionInParent(m_vtkWidget->rect());
    }
    if (!m_confirmCorner->isHidden()) m_confirmCorner->raise();
}

void ViewAndShortcutController::toggleSpacebarPalette()
{
    if (!m_spaceOverlay || !m_vtkWidget) return;
    if (m_spaceOverlay->isVisible()) { m_spaceOverlay->hide(); return; }
    m_spaceOverlay->setGeometry(m_vtkWidget->rect());
    m_spaceOverlay->show();
    m_spaceOverlay->raise();
    m_spaceOverlay->setFocus();
}

void ViewAndShortcutController::triggerSKeyShortcutBar()
{
    if (!m_shortcutPopup || !m_vtkWidget) return;
    if (m_shortcutPopup->isVisible()) { m_shortcutPopup->hide(); return; }

    std::vector<TubeCAD::UI::ShortcutCommandEntry> allCmds;
    QSet<QString> seenIds;
    auto addCmd = [&](const QString& id, const QString& label, const QString& icon, const QString& tip) {
        if (seenIds.contains(id)) return;
        seenIds.insert(id);
        allCmds.push_back({id, label, icon, bilingualKeywordsForCommand(id, tip)});
    };
#ifdef TUBECAD_HAS_FUSION_SHELL
    for (const auto& s : TubeCAD::AppShell::kRibbonSpecs) {
        const QString id = QString::fromUtf8(s.id);
        if (id == QLatin1String("export.undo") || id == QLatin1String("export.redo") ||
            id == QLatin1String("datum.new_sketch")) continue;
        addCmd(id, QString::fromUtf8(s.label), QString::fromUtf8(s.icon), QString::fromUtf8(s.tooltip));
    }
#endif
    addCmd(QStringLiteral("sketch.center_rect"), QStringLiteral("Center Rect"), QStringLiteral("sk_rect"), QStringLiteral("Center rectangle with construction diagonals"));
    addCmd(QStringLiteral("sketch.rect"), QStringLiteral("Corner Rect"), QStringLiteral("sk_rect"), QStringLiteral("2-point corner rectangle"));
    addCmd(QStringLiteral("sketch.three_pt_rect"), QStringLiteral("3-Pt Rect"), QStringLiteral("sk_rect"), QStringLiteral("3-point skewed rectangle"));
    addCmd(QStringLiteral("sketch.normal_to"), QStringLiteral("Normal To"), QStringLiteral("view_front"), QStringLiteral("Align camera normal to plane or flip 180"));

    QString modeTitle = QStringLiteral("3D Part");
    m_lastShortcutModeKey = QStringLiteral("Solid3D");
    QStringList wantedIds;
    if (m_sketchSession && m_sketchSession->currentSketch()) {
        modeTitle = QStringLiteral("SKETCH 2D");
        m_lastShortcutModeKey = QStringLiteral("Sketch2D");
        wantedIds = {"sketch.line","sketch.center_rect","sketch.circle","sketch.slot","sketch.power_trim",
                     "sketch.dim","sketch.convert_entities","sketch.intersection_curve","sketch.to_extrude","sketch.to_cut"};
    } else if (m_fusionShell && m_fusionShell->ribbonBar()) {
        const auto tab = m_fusionShell->ribbonBar()->activeTab();
        if (tab == TubeCAD::App::WorkflowTab::DatumSTL || tab == TubeCAD::App::WorkflowTab::ScanPrep) {
            modeTitle = QStringLiteral("Scan & Datum");
            m_lastShortcutModeKey = QStringLiteral("DatumSTL");
            wantedIds = {"datum.fit_plane","datum.fit_cylinder","datum.stud_bolt","datum.point","datum.line_2pt",
                         "datum.construct_plane","datum.live_slice","part.new_sketch","scan.measure","scan.crop_box"};
        } else if (tab == TubeCAD::App::WorkflowTab::TubeFrame) {
            modeTitle = QStringLiteral("Tube Frame");
            m_lastShortcutModeKey = QStringLiteral("TubeFrame");
            wantedIds = {"tube.bent_tube","tube.cut_weld","tube.quick_notch","tube.auto_notch_all","tube.corner_gusset",
                         "tube.mirror_tube","tube.end_cap","tube.welding_jig","tube.dfm_check","scan.measure"};
        } else {
            wantedIds = {"part.new_sketch","part.extrude","part.cut_extrude","part.fillet","part.chamfer",
                         "part.hole_wizard","part.pattern_3d","part.offset_face","part.split_body","part.shell"};
        }
    }
    const QStringList modePins = m_pinnedByMode.value(m_lastShortcutModeKey);
    for (int i = modePins.size() - 1; i >= 0; --i) {
        wantedIds.removeAll(modePins[i]);
        wantedIds.prepend(modePins[i]);
    }

    std::vector<TubeCAD::UI::ShortcutCommandEntry> modeCmds;
    for (const QString& id : wantedIds) {
        for (const auto& c : allCmds) if (c.id == id) { modeCmds.push_back(c); break; }
        if (modeCmds.size() >= 10) break;
    }
    const QPoint localPt = m_vtkWidget->mapFromGlobal(QCursor::pos());
    m_shortcutPopup->openForMode(modeTitle, modeCmds, allCmds, localPt, m_vtkWidget->rect());
}

void ViewAndShortcutController::triggerDKeyConfirmOrBreadcrumb()
{
    if (!m_vtkWidget || !m_confirmPill) return;
    if (m_confirmPill->isVisible()) { m_confirmPill->hide(); return; }
    const QPoint localPt = m_vtkWidget->mapFromGlobal(QCursor::pos());
    if (m_fusionShell && m_fusionShell->floatingCommandCard() && m_fusionShell->floatingCommandCard()->isVisible()) {
        auto* card = m_fusionShell->floatingCommandCard();
        m_confirmPill->configureAndShow(QStringLiteral("✓ OK"), card->isCommitEnabled(),
                                        tr("Complete required inputs on the Command Card first"),
                                        localPt, m_vtkWidget->rect());
        return;
    }
    if (m_sketchSession && m_sketchSession->currentSketch()) {
        m_confirmPill->configureAndShow(QStringLiteral("✓ Finish Sketch"), true, QString(), localPt, m_vtkWidget->rect());
        return;
    }
    if (m_breadcrumbBar && m_breadcrumbBar->hasChain()) {
        m_breadcrumbBar->moveNearPointClamped(localPt, m_vtkWidget->rect());
        emit statusMessage(tr("Selection Breadcrumbs moved to pointer [D]"));
    }
}

void ViewAndShortcutController::restorePreviousView()
{
    if (m_viewHistory.empty()) return;
    const auto prev = m_viewHistory.back();
    m_viewHistory.pop_back();
    applyCameraPose({QStringLiteral("prev"), tr("Previous View"), prev.eyeDir, prev.viewUp}, false);
}

void ViewAndShortcutController::saveNamedView()
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    bool ok = false;
    const QString name = QInputDialog::getText(m_vtkWidget, tr("Save Named View"), tr("View name:"),
                                               QLineEdit::Normal, tr("MountView1"), &ok).trimmed();
    if (!ok || name.isEmpty()) return;
    vtkCamera* cam = m_vtkWidget->getRenderer()->GetActiveCamera();
    double pos[3], fp[3], up[3]; cam->GetPosition(pos); cam->GetFocalPoint(fp); cam->GetViewUp(up);
    m_savedViews.insert(m_savedViews.begin(), {name, TubeCAD::Geometry::Vector3(pos[0]-fp[0], pos[1]-fp[1], pos[2]-fp[2]).normalized(), {up[0], up[1], up[2]}});
    if (m_savedViews.size() > 3) m_savedViews.resize(3);
    QStringList names; for (const auto& sv : m_savedViews) names << sv.name;
    if (m_spaceOverlay) m_spaceOverlay->setSavedViewNames(names);
    saveSettings();
}

void ViewAndShortcutController::setSelectedPlaneId(int planeId)
{
    m_selectedPlaneId = planeId;
    m_selectedSolidFacePlane.reset();
    if (m_breadcrumbBar) m_breadcrumbBar->setChain({});
}

void ViewAndShortcutController::setSelectedSolidFacePlane(const TubeCAD::Geometry::Plane& plane, const QString& label)
{
    m_selectedSolidFacePlane = plane;
    m_selectedSolidFaceLabel = label;
}

int ViewAndShortcutController::findMatchingReferencePlaneId(
    const TubeCAD::Geometry::Plane& plane, QString& outPlaneName) const
{
    if (!m_partDocument) return 0;
    const auto sn = plane.normal().normalized();
    const auto so = plane.origin();
    for (const auto& rp : m_partDocument->referencePlanes()) {
        const auto rn = rp.plane.normal().normalized();
        if (std::abs(sn.dot(rn)) >= 0.9995 && std::abs(rp.plane.signedDistance(so)) <= 1e-2) {
            outPlaneName = rp.name;
            return rp.id;
        }
    }
    return 0;
}

void ViewAndShortcutController::updateBreadcrumbsForPlane(int planeId)
{
    setSelectedPlaneId(planeId);
}

void ViewAndShortcutController::updateBreadcrumbsForSketch(int sketchId)
{
    if (!m_breadcrumbBar || !m_partDocument) return;
    auto* sk = m_partDocument->sketch(sketchId);
    if (!sk) return;
    std::vector<TubeCAD::UI::BreadcrumbNodeItem> chain;
    chain.push_back({QStringLiteral("sketch"), sketchId, sk->name(), true});
    QString plName;
    const int plId = findMatchingReferencePlaneId(sk->plane(), plName);
    if (plId != 0) chain.push_back({QStringLiteral("plane"), plId, plName, false});
    m_breadcrumbBar->setChain(chain);
}

void ViewAndShortcutController::updateBreadcrumbsForFeature(int featureId)
{
    if (!m_breadcrumbBar || !m_partDocument) return;
    if (m_fusionShell && m_fusionShell->floatingCommandCard() && m_fusionShell->floatingCommandCard()->isVisible()) return;
    auto* f = m_partDocument->feature(featureId);
    if (!f) return;

    QString bodyLabel = QStringLiteral("Solid Body");
    int foundBodyId = -1;
    for (const auto& b : m_partDocument->bodyRegistry().activeBodies()) {
        if (b.sourceFeatureId == featureId) {
            foundBodyId = b.bodyId;
            bodyLabel = b.name.isEmpty() ? QStringLiteral("Solid Body #%1").arg(b.bodyId) : b.name;
            break;
        }
    }
    if (bodyLabel == QLatin1String("Solid Body") && !m_partDocument->bodyRegistry().activeBodies().empty()) {
        const auto& lastBody = m_partDocument->bodyRegistry().activeBodies().back();
        foundBodyId = lastBody.bodyId;
        bodyLabel = lastBody.name.isEmpty() ? QStringLiteral("Solid Body #%1").arg(lastBody.bodyId) : lastBody.name;
    }
    if (bodyLabel.compare(f->name(), Qt::CaseInsensitive) == 0) {
        bodyLabel = (foundBodyId >= 0) ? QStringLiteral("Solid Body #%1").arg(foundBodyId)
                                       : QStringLiteral("Solid Body");
    }

    std::vector<TubeCAD::UI::BreadcrumbNodeItem> chain;
    chain.push_back({QStringLiteral("body"), featureId, bodyLabel, false});
    chain.push_back({QStringLiteral("feature"), featureId, f->name(), true});

    TubeCAD::Model::Sketch* foundSketch = nullptr;
    for (int pid : TubeCAD::Model::PartHistoryOps::directParentsOf(*m_partDocument, featureId)) {
        if (auto* sk = m_partDocument->sketch(pid)) {
            foundSketch = sk;
            chain.push_back({QStringLiteral("sketch"), pid, sk->name(), false});
            break;
        }
    }
    if (foundSketch) {
        QString plName;
        const int plId = findMatchingReferencePlaneId(foundSketch->plane(), plName);
        if (plId != 0) chain.push_back({QStringLiteral("plane"), plId, plName, false});
    }
    m_breadcrumbBar->setChain(chain);
}

void ViewAndShortcutController::clearBreadcrumbs()
{
    if (m_breadcrumbBar) m_breadcrumbBar->setChain({});
}

void ViewAndShortcutController::loadSettings()
{
    QSettings s(QStringLiteral("TubeCAD"), QStringLiteral("SolidWorksInspire"));
    m_axoMode = static_cast<TubeCAD::Model::AxonometricMode>(std::clamp(s.value(QStringLiteral("axoMode"), 0).toInt(), 0, 2));
    for (const QString& mode : {QStringLiteral("DatumSTL"), QStringLiteral("Sketch2D"), QStringLiteral("Solid3D"), QStringLiteral("TubeFrame")}) {
        m_pinnedByMode[mode] = s.value(QStringLiteral("shortcutBar/%1").arg(mode)).toStringList();
    }
    if (m_spaceOverlay) m_spaceOverlay->setAxonometricMode(m_axoMode);
}

void ViewAndShortcutController::saveSettings() const
{
    QSettings s(QStringLiteral("TubeCAD"), QStringLiteral("SolidWorksInspire"));
    s.setValue(QStringLiteral("axoMode"), static_cast<int>(m_axoMode));
    for (auto it = m_pinnedByMode.cbegin(); it != m_pinnedByMode.cend(); ++it) {
        s.setValue(QStringLiteral("shortcutBar/%1").arg(it.key()), it.value());
    }
}
