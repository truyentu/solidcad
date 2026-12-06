// src/app/SheetMetalTriViewController.cpp
#include "SheetMetalTriViewController.h"

#include "FusionShellController.h"
#include "MainWindow.h"
#include "SheetMetalController.h"
#include "viewer/SheetMetalOverlay.h"
#include "viewer/VTKViewerWidget.h"

#include <QDockWidget>
#include <QSaveFile>
#include <QStringList>
#include <QUndoStack>
#include <QWidget>

#include <algorithm>
#include <cmath>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/SheetMetalCore/SheetMetalCodec.h>
#include <TubeCAD/SheetMetalCore/SheetMetalDxfExporter.h>
#include <TubeCAD/UI/Shell/EngineeringStatusBarV2.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>

#include <BRepPrimAPI_MakeBox.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

namespace TubeCAD::AppShell {

SheetMetalTriViewController::SheetMetalTriViewController(
    MainWindow* mainWindow,
    VTKViewerWidget* vtkWidget,
    FusionShellController* shell,
    SheetMetalController* sheetCtrl,
    QUndoStack* undoStack,
    TubeCAD::UI::EngineeringStatusBarV2* statusBar,
    QObject* parent)
    : QObject(parent)
    , m_mw(mainWindow)
    , m_vtk(vtkWidget)
    , m_shell(shell)
    , m_sheetCtrl(sheetCtrl)
    , m_undoStack(undoStack)
    , m_statusBar(statusBar)
{
    if (m_mw) {
        m_triViewDock = new QDockWidget(QStringLiteral("Tri-View Flat 2D"), m_mw);
        m_triViewDock->setObjectName(QStringLiteral("SheetMetalTriViewDock"));
        m_triViewDock->setAllowedAreas(Qt::RightDockWidgetArea);
        m_triViewDock->setFeatures(QDockWidget::NoDockWidgetFeatures);
        auto* zeroTitle = new QWidget(m_triViewDock);
        zeroTitle->setFixedHeight(0);
        m_triViewDock->setTitleBarWidget(zeroTitle);

        m_drawer = new TubeCAD::UI::SheetMetalTriViewDrawer(m_triViewDock);
        m_triViewDock->setWidget(m_drawer);
        m_mw->addDockWidget(Qt::RightDockWidgetArea, m_triViewDock);
        m_triViewDock->hide();

        connect(m_drawer, &TubeCAD::UI::SheetMetalTriViewDrawer::activePartChanged, this, [this](int partId) {
            if (m_sheetCtrl && m_sheetCtrl->session()) {
                m_sheetCtrl->session()->activePartId = partId;
                m_sheetCtrl->refreshAssemblyViews();
            }
        });
        connect(m_drawer, &TubeCAD::UI::SheetMetalTriViewDrawer::bendSelected,
                this, &SheetMetalTriViewController::onBendSelected);
        connect(m_drawer, &TubeCAD::UI::SheetMetalTriViewDrawer::bendInlineEdited,
                this, &SheetMetalTriViewController::onBendInlineEdited);
        connect(m_drawer, &TubeCAD::UI::SheetMetalTriViewDrawer::dfmMarkerClicked,
                this, &SheetMetalTriViewController::onLocateViolation);
        connect(m_drawer, &TubeCAD::UI::SheetMetalTriViewDrawer::exportCsvRequested,
                this, &SheetMetalTriViewController::onExportBendCsv);
        connect(m_drawer, &TubeCAD::UI::SheetMetalTriViewDrawer::closeRequested, this, [this]() {
            toggleTriView(false);
        });
    }

    if (m_vtk) {
        m_foldBar = new TubeCAD::UI::SheetMetalFoldSimBar(m_vtk);
        connect(m_foldBar, &TubeCAD::UI::SheetMetalFoldSimBar::progressChanged, this, [this](double pct) {
            m_foldProgressPct = pct;
            updateFoldSimFrame();
        });
        connect(m_foldBar, &TubeCAD::UI::SheetMetalFoldSimBar::punchTypeChanged, this, [this](int idx) {
            m_punchType = idx;
            updateFoldSimFrame();
        });
        connect(m_foldBar, &TubeCAD::UI::SheetMetalFoldSimBar::closeRequested, this, [this]() {
            toggleFoldSim(false);
        });

        m_dfmHud = new TubeCAD::UI::PressBrakeDfmHudCard(m_vtk);
        connect(m_dfmHud, &TubeCAD::UI::PressBrakeDfmHudCard::locateViolationRequested,
                this, &SheetMetalTriViewController::onLocateViolation);
        connect(m_dfmHud, &TubeCAD::UI::PressBrakeDfmHudCard::closeRequested, this, [this]() {
            showDfmHud(false);
        });
    }

    if (m_shell) {
        connect(m_shell, &FusionShellController::viewportResized, this, [this](const QRect&) {
            handleViewportResized();
        });
    }
    if (m_sheetCtrl) {
        connect(m_sheetCtrl, &SheetMetalController::assemblyUpdated, this, &SheetMetalTriViewController::refreshAll);
    }
}

SheetMetalTriViewController::~SheetMetalTriViewController() = default;

void SheetMetalTriViewController::setDarkTheme(bool dark)
{
    m_darkTheme = dark;
    if (m_drawer) m_drawer->setDarkTheme(dark);
    if (m_foldBar) m_foldBar->setDarkTheme(dark);
    if (m_dfmHud) m_dfmHud->setDarkTheme(dark);
}

void SheetMetalTriViewController::toggleTriView(bool enabled)
{
    if (!m_triViewDock || !m_drawer) return;
    if (m_sheetCtrl && m_sheetCtrl->session()) {
        m_sheetCtrl->session()->triViewActive = enabled;
        // Tri-View keeps 3D viewport folded while showing Live 2D Flat side-by-side!
        if (enabled && m_sheetCtrl->session()->flattenPreviewActive) {
            m_sheetCtrl->toggleFlattenPreview(false);
        }
    }
    m_triViewDock->setVisible(enabled);
    if (enabled && m_mw) {
        m_mw->resizeDocks({m_triViewDock}, {472}, Qt::Horizontal);
    }
    if (m_shell) m_shell->setRibbonActionChecked(QStringLiteral("sheet.triview_toggle"), enabled);

    // Show Press-Brake Live DFM HUD when Tri-View opens and no floating command card occupies top-left
    const bool cardOpen = m_shell && m_shell->floatingCommandCard() && m_shell->floatingCommandCard()->isVisible();
    showDfmHud(enabled && !cardOpen);

    if (m_sheetCtrl) m_sheetCtrl->refreshAssemblyViews(); // syncs Sidebar Flat-Pattern1 (Live Sync) [ACTIVE] + calls refreshAll()
    else refreshAll();
    handleViewportResized();

    if (m_statusBar) {
        m_statusBar->setPromptText(
            enabled ? QStringLiteral("Simultaneous Tri-View (UP-01): 3D Folded + Live 2D Flat + Interactive Bend Table")
                    : QStringLiteral("Tri-View Flat 2D closed"),
            false);
    }
}

void SheetMetalTriViewController::toggleFoldSim(bool enabled)
{
    if (!m_foldBar) return;
    if (m_sheetCtrl && m_sheetCtrl->session()) {
        m_sheetCtrl->session()->foldSimActive = enabled;
        m_sheetCtrl->session()->foldSimProgress01 = enabled ? (m_foldProgressPct / 100.0) : 1.0;
    }
    if (m_shell) m_shell->setRibbonActionChecked(QStringLiteral("sheet.fold_sim"), enabled);

    if (enabled) {
        m_foldBar->show();
        handleViewportResized();
        if (m_sheetCtrl) m_sheetCtrl->refreshAssemblyViews(); // hides static 100% solid & calls updateFoldSimFrame()
        else updateFoldSimFrame();
    } else {
        m_foldBar->hide();
        if (m_sheetCtrl) {
            if (auto* ov = m_sheetCtrl->overlay()) ov->clearGhostPreview();
            m_sheetCtrl->refreshAssemblyViews();
        }
        if (m_statusBar) {
            m_statusBar->setPromptText(QStringLiteral("Fold Simulation closed - 100% Folded 3D restored"), false);
        }
    }
    emit foldSimVisibilityChanged(enabled);
}

void SheetMetalTriViewController::showDfmHud(bool visible)
{
    if (!m_dfmHud) return;
    const bool hasPart = m_sheetCtrl && m_sheetCtrl->session() && m_sheetCtrl->session()->activePart() != nullptr;
    m_dfmHud->setVisible(visible && hasPart);
    if (visible && hasPart) handleViewportResized();
}

void SheetMetalTriViewController::handleViewportResized()
{
    if (!m_vtk) return;
    const QRect r = m_vtk->rect();
    if (m_foldBar && m_foldBar->isVisible()) m_foldBar->repositionInParent(r);
    if (m_dfmHud && m_dfmHud->isVisible()) m_dfmHud->repositionTopLeft(r);
}

bool SheetMetalTriViewController::isTriViewVisible() const { return m_triViewDock && m_triViewDock->isVisible(); }
bool SheetMetalTriViewController::isFoldSimVisible() const { return m_foldBar && m_foldBar->isVisible(); }
bool SheetMetalTriViewController::isDfmHudVisible() const { return m_dfmHud && m_dfmHud->isVisible(); }

TubeCAD::UI::FlatPatternCanvasData SheetMetalTriViewController::buildCanvasData(
    const TubeCAD::SheetMetalCore::SheetMetalPart& part,
    const TubeCAD::SheetMetalCore::FlatPatternProjection2D& flat,
    const TubeCAD::SheetMetalCore::PressBrakeDfmReport& dfm)
{
    TubeCAD::UI::FlatPatternCanvasData out;
    out.valid = flat.valid;
    if (!flat.valid) return out;
    out.minX = flat.minX; out.minY = flat.minY;
    out.maxX = flat.maxX; out.maxY = flat.maxY;
    out.blankLengthMm = flat.blankLengthMm;
    out.blankWidthMm = flat.blankWidthMm;
    out.grainDirectionDeg = flat.grainDirectionDeg;
    out.hasSelfIntersection = dfm.hasCode(QStringLiteral("ERR_FLAT_SELF_INTERSECTION"));

    for (const auto& p : flat.outerBoundaryCCW) out.outerBoundaryCCW.emplace_back(p.x, p.y);
    for (const auto& loop : flat.innerCutLoopsCW) {
        std::vector<QPointF> pts;
        for (const auto& p : loop) pts.emplace_back(p.x, p.y);
        out.innerCutLoopsCW.push_back(std::move(pts));
    }
    for (const auto& st : flat.etchPolylines) {
        std::vector<QPointF> pts;
        for (const auto& p : st) pts.emplace_back(p.x, p.y);
        out.etchPolylines.push_back(std::move(pts));
    }
    for (const auto& patch : flat.flangePatches) {
        std::vector<QPointF> pts;
        for (const auto& p : patch.polygonCCW) pts.emplace_back(p.x, p.y);
        out.flangePolygons.push_back(std::move(pts));
    }

    for (const auto& bl : flat.bendLines) {
        out.bendLines.push_back({bl.bendId, bl.sequenceOrder, bl.isBendUp, bl.isRip, bl.angleDeg,
                                 bl.insideRadiusMm, bl.kFactor, bl.bendAllowanceMm,
                                 QPointF(bl.p0.x, bl.p0.y), QPointF(bl.p1.x, bl.p1.y)});
    }
    for (int i = 0; i < static_cast<int>(dfm.violations.size()); ++i) {
        const auto& v = dfm.violations[static_cast<std::size_t>(i)];
        out.dfmMarkers.push_back({i, v.bendId, v.severity == TubeCAD::SheetMetalCore::DfmSeverity::Error,
                                  QPointF(v.locationFlat2D.x, v.locationFlat2D.y),
                                  QStringLiteral("%1 < %2").arg(v.actualValueMm, 0, 'f', 1).arg(v.requiredValueMm, 0, 'f', 1)});
    }
    Q_UNUSED(part);
    return out;
}

std::vector<TubeCAD::UI::BendTableRowView> SheetMetalTriViewController::buildBendTableRows(
    const TubeCAD::SheetMetalCore::SheetMetalPart& part,
    const TubeCAD::SheetMetalCore::PressBrakeDfmReport& dfm)
{
    std::vector<TubeCAD::UI::BendTableRowView> rows;
    rows.reserve(part.bendTree.size());
    for (const auto& b : part.bendTree) {
        TubeCAD::UI::BendTableRowView r;
        r.bendId = b.id;
        r.sequenceOrder = b.sequenceOrder;
        r.isBendUp = (b.direction == TubeCAD::SheetMetalCore::BendDirection::Up);
        r.isRip = (b.edgeState == TubeCAD::SheetMetalCore::BendEdgeState::Rip);
        r.angleDeg = b.bendAngleDeg;
        r.insideRadiusMm = b.effectiveRadiusMm(part.activeRule);
        r.kFactor = b.effectiveKFactor(part.activeRule);
        r.bendAllowanceMm = b.computedAllowanceMm;
        for (const auto& v : dfm.violations) {
            if (v.bendId == b.id || v.flangeId == b.childFlangeId) {
                r.hasDfmAlert = true;
                r.dfmLabel = (v.code == QLatin1String("WARN_HOLE_TO_BEND") || v.code == QLatin1String("WARN_SLOT_TO_BEND"))
                    ? QStringLiteral("! Hole")
                    : (v.code == QLatin1String("WARN_MIN_FLANGE_VDIE") ? QStringLiteral("! Lmin") : QStringLiteral("! DFM"));
                break;
            }
        }
        rows.push_back(r);
    }
    return rows;
}

std::vector<TubeCAD::UI::PressBrakeDfmRuleSummary> SheetMetalTriViewController::buildDfmRuleSummaries(
    const TubeCAD::SheetMetalCore::SheetMetalPart& part,
    const TubeCAD::SheetMetalCore::PressBrakeDfmReport& dfm)
{
    auto findFirstIdx = [&](const QStringList& codes) -> int {
        for (int i = 0; i < static_cast<int>(dfm.violations.size()); ++i) {
            if (codes.contains(dfm.violations[static_cast<std::size_t>(i)].code)) return i;
        }
        return -1;
    };

    const int iSelf = findFirstIdx({QStringLiteral("ERR_FLAT_SELF_INTERSECTION")});
    const int iFlange = findFirstIdx({QStringLiteral("WARN_MIN_FLANGE_VDIE")});
    const int iHole = findFirstIdx({QStringLiteral("WARN_HOLE_TO_BEND"), QStringLiteral("WARN_SLOT_TO_BEND")});
    const int iRelief = findFirstIdx({QStringLiteral("WARN_MISSING_RELIEF")});

    const auto& r = part.activeRule;
    std::vector<TubeCAD::UI::PressBrakeDfmRuleSummary> out;
    out.push_back({
        iSelf < 0 ? QStringLiteral("Flat Self-Intersection: 0 overlaps")
                  : QStringLiteral("Flat Self-Intersection: Overlap > 0.01 mm2"),
        iSelf < 0, true, iSelf
    });
    out.push_back({
        iFlange < 0 ? QStringLiteral("Min Flange (V%1): >= %2 mm OK").arg(static_cast<int>(std::llround(r.vDieWidthMm))).arg(r.minFlangeLengthMm(), 0, 'f', 1)
                    : QStringLiteral("Min Flange: %1 < %2 mm")
                          .arg(dfm.violations[static_cast<std::size_t>(iFlange)].actualValueMm, 0, 'f', 1)
                          .arg(dfm.violations[static_cast<std::size_t>(iFlange)].requiredValueMm, 0, 'f', 1),
        iFlange < 0, false, iFlange
    });
    out.push_back({
        iHole < 0 ? QStringLiteral("Hole/Slot-to-Bend: >= %1 mm OK").arg(r.minHoleToBendMm(), 0, 'f', 1)
                  : QStringLiteral("Hole-to-Bend: %1 < %2 mm")
                        .arg(dfm.violations[static_cast<std::size_t>(iHole)].actualValueMm, 0, 'f', 1)
                        .arg(dfm.violations[static_cast<std::size_t>(iHole)].requiredValueMm, 0, 'f', 1),
        iHole < 0, false, iHole
    });
    out.push_back({
        iRelief < 0 ? QStringLiteral("Bend Relief: >= T+R (%1 mm) OK").arg(r.minReliefDepthMm(), 0, 'f', 1)
                    : QStringLiteral("Bend Relief: %1 < %2 mm")
                          .arg(dfm.violations[static_cast<std::size_t>(iRelief)].actualValueMm, 0, 'f', 1)
                          .arg(dfm.violations[static_cast<std::size_t>(iRelief)].requiredValueMm, 0, 'f', 1),
        iRelief < 0, false, iRelief
    });
    return out;
}

void SheetMetalTriViewController::refreshAll()
{
    if (!m_sheetCtrl || !m_sheetCtrl->session()) return;
    auto& session = *m_sheetCtrl->session();

    if (m_drawer) {
        std::vector<std::pair<int, QString>> partList;
        for (const auto& p : session.assembly.parts()) partList.emplace_back(p.id, p.name);
        m_drawer->setPartList(partList, session.activePartId);
    }

    const auto* part = session.activePart();
    if (!part) {
        if (m_drawer) {
            m_drawer->setFlatPatternData({});
            m_drawer->setBendTableRows({});
        }
        if (m_dfmHud) m_dfmHud->hide();
        return;
    }

    const auto& flat = session.lastFlatPattern;
    const auto& dfm = session.lastDfmReport;

    if (m_drawer) {
        m_drawer->setReadOnlyMode(part->rollbackAfterOpId >= 0);
        m_drawer->setFlatPatternData(buildCanvasData(*part, flat, dfm));
        m_drawer->setBendTableRows(buildBendTableRows(*part, dfm));
        if (m_selectedBendId > 0) m_drawer->setSelectedBendId(m_selectedBendId);
    }
    if (m_dfmHud) {
        m_dfmHud->setRuleSummaries(buildDfmRuleSummaries(*part, dfm), dfm.allClear);
        if (m_dfmHud->isVisible()) handleViewportResized();
    }
    if (isFoldSimVisible()) updateFoldSimFrame();
}

void SheetMetalTriViewController::onBendSelected(int bendId)
{
    m_selectedBendId = bendId;
    if (!m_sheetCtrl || !m_sheetCtrl->session()) return;
    const auto* part = m_sheetCtrl->session()->activePart();
    if (!part) return;
    const auto* bend = part->findBendById(bendId);
    if (!bend) return;

    if (auto* ov = m_sheetCtrl->overlay()) {
        TubeCAD::App::SheetGhostPreviewData hl;
        const auto o = bend->bendAxisOrigin;
        const auto d = bend->bendAxisDir.normalized();
        const double half = std::max(15.0, 0.5 * bend->bendLineLengthMm);
        TubeCAD::App::SheetRipEdge3D seg;
        seg.start = Eigen::Vector3d(o.x() - half * d.x(), o.y() - half * d.y(), o.z() - half * d.z());
        seg.end = Eigen::Vector3d(o.x() + half * d.x(), o.y() + half * d.y(), o.z() + half * d.z());
        seg.isRip = (bend->edgeState == TubeCAD::SheetMetalCore::BendEdgeState::Rip);
        hl.ripOrBendEdges.push_back(seg);
        ov->setGhostPreview(hl);
    }
    if (m_statusBar) {
        m_statusBar->setPromptText(
            QStringLiteral("Synced Bend B%1 | Seq #%2 | %3 %4 deg | R=%5mm K=%6 BA=%7mm")
                .arg(bend->id).arg(bend->sequenceOrder)
                .arg(bend->direction == TubeCAD::SheetMetalCore::BendDirection::Up ? QStringLiteral("UP") : QStringLiteral("DN"))
                .arg(bend->bendAngleDeg, 0, 'f', 1)
                .arg(bend->effectiveRadiusMm(part->activeRule), 0, 'f', 2)
                .arg(bend->effectiveKFactor(part->activeRule), 0, 'f', 2)
                .arg(bend->computedAllowanceMm, 0, 'f', 2),
            false);
    }
}

void SheetMetalTriViewController::onBendInlineEdited(const TubeCAD::UI::BendInlineEditRequest& req)
{
    if (!m_sheetCtrl || !m_sheetCtrl->session()) return;
    auto& session = *m_sheetCtrl->session();
    auto* part = session.activePart();
    if (!part) return;

    const QJsonObject beforeJson = TubeCAD::SheetMetalCore::SheetMetalCodec::serializeAssembly(session.assembly);
    TubeCAD::SheetMetalCore::InlineBendEditSpec edit;
    edit.bendId = req.bendId;
    edit.sequenceOrder = req.sequenceOrder;
    edit.insideRadiusMm = req.insideRadiusMm;
    edit.kFactor = req.kFactor;
    if (req.isRip.has_value()) {
        edit.edgeState = *req.isRip ? TubeCAD::SheetMetalCore::BendEdgeState::Rip
                                    : TubeCAD::SheetMetalCore::BendEdgeState::Bend;
    }

    const auto res = TubeCAD::SheetMetalCore::FlatPatternEngine::editBendInline(*part, edit);
    if (!res.ok) {
        if (m_statusBar) m_statusBar->setPromptText(QStringLiteral("Bend edit rejected: %1").arg(res.errorMessage), false);
        refreshAll();
        return;
    }

    session.refreshMetricsAndDfm();
    const QJsonObject afterJson = TubeCAD::SheetMetalCore::SheetMetalCodec::serializeAssembly(session.assembly);
    if (m_undoStack) {
        m_undoStack->push(session.makeSnapshotUndoCommand(
            QStringLiteral("Edit Bend B%1").arg(req.bendId), beforeJson, afterJson).release());
    }
    if (m_drawer) m_drawer->setRecomputeLatencyMs(res.totalRecomputeMs);
    m_sheetCtrl->refreshAssemblyViews();
}

void SheetMetalTriViewController::onLocateViolation(int violationIndex)
{
    if (!m_sheetCtrl || !m_sheetCtrl->session()) return;
    const auto& dfm = m_sheetCtrl->session()->lastDfmReport;
    if (violationIndex < 0 || violationIndex >= static_cast<int>(dfm.violations.size())) return;

    const auto& v = dfm.violations[static_cast<std::size_t>(violationIndex)];
    if (m_drawer && m_drawer->canvas2D()) {
        m_drawer->canvas2D()->focusPoint2D(QPointF(v.locationFlat2D.x, v.locationFlat2D.y));
        if (v.bendId > 0) m_drawer->setSelectedBendId(v.bendId);
    }
    if (auto* ov = m_sheetCtrl->overlay()) {
        TubeCAD::App::SheetGhostPreviewData hl;
        hl.dfmMarkers.push_back({{v.location3D.x(), v.location3D.y(), v.location3D.z()},
                                 v.severity == TubeCAD::SheetMetalCore::DfmSeverity::Error, v.code, v.message});
        ov->setGhostPreview(hl);
    }
    if (m_statusBar) {
        m_statusBar->setPromptText(QStringLiteral("DFM Locate [%1]: %2").arg(v.code, v.message), false);
    }
}

void SheetMetalTriViewController::onExportBendCsv()
{
    if (!m_sheetCtrl || !m_sheetCtrl->session()) return;
    auto& session = *m_sheetCtrl->session();
    const auto* part = session.activePart();
    if (!part) return;
    if (!session.requestSavePathCallback) return;

    const QString outPath = session.requestSavePathCallback(
        part->name + QStringLiteral("_Bend_Tables.csv"), QStringLiteral("CSV Files (*.csv)"));
    if (outPath.isEmpty()) return;
    QSaveFile f(outPath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(TubeCAD::SheetMetalCore::SheetMetalDxfExporter::formatBendTablesCsv(*part).toUtf8());
        if (f.commit() && m_statusBar) {
            m_statusBar->setPromptText(QStringLiteral("Exported Bend Table CSV: %1").arg(outPath), false);
        }
    }
}

void SheetMetalTriViewController::updateFoldSimFrame()
{
    if (!m_foldBar || !m_sheetCtrl || !m_sheetCtrl->session()) return;
    auto& session = *m_sheetCtrl->session();
    const auto* part = session.activePart();
    if (!part) return;

    const double t01 = std::clamp(m_foldProgressPct / 100.0, 0.0, 1.0);
    session.foldSimProgress01 = t01;
    const auto frame = TubeCAD::SheetMetalCore::FoldSimulationEngine::simulateGlobalProgress(*part, t01, true);
    const auto pType = (m_punchType == 1) ? TubeCAD::SheetMetalCore::PunchProfileType::Straight
                                          : TubeCAD::SheetMetalCore::PunchProfileType::Gooseneck;
    const auto col = TubeCAD::SheetMetalCore::FoldSimulationEngine::checkSequentialPunchCollisions(*part, pType);

    TubeCAD::UI::FoldSimBarView view;
    view.progressPct = m_foldProgressPct;
    view.punchTypeIndex = m_punchType;
    view.vDieWidthMm = part->activeRule.vDieWidthMm;
    view.minClearanceMm = col.globalMinClearanceMm;
    view.hasCollision = col.hasCollision;
    view.advisoryLabel = col.advisoryLabel;
    view.activeBendAngleDeg = part->bendTree.empty() ? 0.0 : (part->bendTree.front().bendAngleDeg * t01);

    QStringList seqLabels;
    for (const auto& b : part->bendTree) seqLabels.push_back(QStringLiteral("B%1").arg(b.id));
    view.sequenceSummary = seqLabels.isEmpty() ? QStringLiteral("No Bends") : (QStringLiteral("Seq: ") + seqLabels.join(QStringLiteral(" -> ")));
    m_foldBar->setState(view);

    if (auto* ov = m_sheetCtrl->overlay()) {
        TubeCAD::App::SheetGhostPreviewData ghost;
        if (frame.valid && !frame.previewShape.IsNull()) {
            ghost.primaryCyanShapes.push_back(frame.previewShape);
        }
        // Build amber advisory Upper Punch envelope aligned to first bend axis & base flange normal
        if (!part->bendTree.empty() && !part->flangeTree.empty()) {
            const auto& b = part->bendTree.front();
            const auto* parentFl = part->findFlangeById(b.parentFlangeId);
            const auto nVec = (parentFl ? parentFl->localPlane.normal() : part->flangeTree.front().localPlane.normal()).normalized();
            const auto dVec = b.bendAxisDir.normalized();
            const auto uVec = nVec.cross(dVec).normalized();
            const double span = std::max(40.0, b.bendLineLengthMm);
            const double pw = (m_punchType == 1) ? 12.0 : 7.0;
            const double lift = part->activeRule.thicknessMm + 6.0;
            const auto o = b.bendAxisOrigin;
            const gp_Pnt corner(o.x() - 0.5 * span * dVec.x() - 0.5 * pw * uVec.x() + lift * nVec.x(),
                                o.y() - 0.5 * span * dVec.y() - 0.5 * pw * uVec.y() + lift * nVec.y(),
                                o.z() - 0.5 * span * dVec.z() - 0.5 * pw * uVec.z() + lift * nVec.z());
            const gp_Ax2 ax(corner, gp_Dir(nVec.x(), nVec.y(), nVec.z()), gp_Dir(dVec.x(), dVec.y(), dVec.z()));
            const TopoDS_Shape punchBox = BRepPrimAPI_MakeBox(ax, span, pw, 36.0).Shape();
            if (col.hasCollision) ghost.warningRedShapes.push_back(punchBox);
            else ghost.bendAmberShapes.push_back(punchBox);
        }
        ov->setGhostPreview(ghost);
    }

    if (m_statusBar) {
        m_statusBar->setPromptText(
            QStringLiteral("Fold Sim %1% (%2 deg) | %3 | Punch: %4 | %5")
                .arg(static_cast<int>(std::llround(m_foldProgressPct)))
                .arg(view.activeBendAngleDeg, 0, 'f', 1)
                .arg(view.advisoryLabel)
                .arg(m_punchType == 1 ? QStringLiteral("Straight") : QStringLiteral("Gooseneck"))
                .arg(col.hasCollision ? QStringLiteral("WARN_PUNCH_COLLISION") : QStringLiteral("SAFE")),
            false);
    }
}

} // namespace TubeCAD::AppShell
#endif
