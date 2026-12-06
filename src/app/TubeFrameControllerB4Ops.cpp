// src/app/TubeFrameControllerB4Ops.cpp
#include "TubeFrameControllerB4Ops.h"

#include "SolidRaycastHelper.h"
#include "TubeFrameController.h"
#include "UnifiedShopExportController.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QTableWidget>
#include <QUndoCommand>
#include <QUndoStack>
#include <QVBoxLayout>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/TubeCore/TubeSectionProfileBuilder.h>
#include <tube/CutWeldTubeTool.h>
#include <tube/TubeDfmAndJigTools.h>
#include <tube/TubeEndCapTool.h>
#include <tube/TubeFabTools.h>
#include <tube/TubeMemberTools.h>
#include <tube/TubeNotchTools.h>
#include <tube/TubeTabAndSlotTool.h>
#include <tube/TubeToolSession.h>
#endif

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::AppShell {

namespace {

double distPointToRay(const Eigen::Vector3d& pt, const Eigen::Vector3d& o, const Eigen::Vector3d& d, double& outT)
{
    const Eigen::Vector3d rel = pt - o;
    const double t = rel.dot(d);
    if (t <= 1e-4) { outT = -1.0; return std::numeric_limits<double>::infinity(); }
    outT = t;
    return (rel - t * d).norm();
}

double distSegmentToRay(
    const Eigen::Vector3d& a, const Eigen::Vector3d& b,
    const Eigen::Vector3d& ro, const Eigen::Vector3d& rd,
    Eigen::Vector3d& outSegPt, double& outRayT)
{
    const Eigen::Vector3d ab = b - a;
    const double abLen2 = ab.squaredNorm();
    if (abLen2 < 1e-9) {
        outSegPt = a;
        return distPointToRay(a, ro, rd, outRayT);
    }
    const Eigen::Vector3d w0 = a - ro;
    const double A = abLen2;
    const double B = ab.dot(rd);
    const double C = 1.0; // rd is unit
    const double D = ab.dot(w0);
    const double E = rd.dot(w0);
    const double denom = A * C - B * B;
    double sc = 0.0, tc = 0.0;
    if (std::abs(denom) > 1e-9) {
        sc = std::clamp((B * E - C * D) / denom, 0.0, 1.0);
        tc = (A * E - B * D) / denom;
    } else {
        sc = 0.5;
        tc = (a + 0.5 * ab - ro).dot(rd);
    }
    if (tc <= 1e-4) { outRayT = -1.0; return std::numeric_limits<double>::infinity(); }
    outSegPt = a + sc * ab;
    outRayT = tc;
    return (outSegPt - (ro + tc * rd)).norm();
}

} // namespace

bool shouldAcceptTubeMemberPick(const QString& cmd)
{
    // F6 Guard: explicitly block bent_tube & cut_weld from receiving sidebar member pre-selection (0,0,0)!
    return cmd == QLatin1String("tube.quick_notch") ||
           cmd == QLatin1String("tube.corner_gusset") ||
           cmd == QLatin1String("tube.mirror_tube") ||
           cmd == QLatin1String("tube.welding_jig") ||
           cmd == QLatin1String("tube.dfm_check") ||
           cmd == QLatin1String("tube.end_cap") ||
           cmd == QLatin1String("tube.tab_and_slot");
}

bool needsTubeSchemaRebind(const QString& cmd, const QString& key)
{
    if (cmd == QLatin1String("tube.cut_weld")) {
        return key == QLatin1String("inputMode") || key == QLatin1String("sectionProfile");
    }
    if (cmd == QLatin1String("tube.end_cap")) {
        return key == QLatin1String("direction") || key == QLatin1String("useRatio");
    }
    if (cmd == QLatin1String("tube.quick_notch")) {
        return key == QLatin1String("notchType");
    }
    return false;
}

QString formatCompactTubeSidebarLabel(const TubeCAD::TubeCore::TubeFrameMember& m)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    QString badge;
    if (m.kind == TubeCAD::TubeCore::TubeMemberKind::BentTube) {
        const int bends = static_cast<int>(m.bentValidation.bendArcs.size());
        badge = QStringLiteral("\u00D8%1\u00D7%2 \u00B7 %3B")
            .arg(m.bentSpec.outerDiameterMm, 0, 'f', 1)
            .arg(m.bentSpec.wallThicknessMm, 0, 'f', 1)
            .arg(bends);
    } else if (m.isBoxSection()) {
        const double w = TubeCAD::TubeCore::TubeSectionProfileBuilder::effectiveWidthMm(m.cutWeldSpec);
        const double h = TubeCAD::TubeCore::TubeSectionProfileBuilder::effectiveHeightMm(m.cutWeldSpec);
        const QString tag = (m.cutWeldSpec.sectionProfile == TubeCAD::TubeCore::TubeSectionProfile::SquareShs)
            ? QStringLiteral("SHS") : QStringLiteral("RHS");
        badge = QStringLiteral("%1 %2\u00D7%3\u00D7%4")
            .arg(tag).arg(w, 0, 'f', 0).arg(h, 0, 'f', 0).arg(m.cutWeldSpec.wallThicknessMm, 0, 'f', 1);
    } else {
        badge = QStringLiteral("\u00D8%1\u00D7%2")
            .arg(m.cutWeldSpec.outerDiameterMm, 0, 'f', 1)
            .arg(m.cutWeldSpec.wallThicknessMm, 0, 'f', 1);
    }
    if (m.hasNotch) badge += QStringLiteral(" \u00B7 N");
    if (m.kind == TubeCAD::TubeCore::TubeMemberKind::BentTube && m.bentValidation.hasClampViolation) {
        badge += QStringLiteral(" Clamp!");
    }
    return QStringLiteral("%1 | %2").arg(m.name(), badge);
#else
    Q_UNUSED(m);
    return {};
#endif
}

SmartTubeSnapHit resolveSmartTubeSnapPoint(
    const Eigen::Vector3d& rayO,
    const Eigen::Vector3d& rayDRaw,
    const TubeCAD::App::TubeToolSession* session,
    const TubeCAD::Model::PartDocument* doc,
    const std::unordered_set<int>& hiddenMemberIds,
    bool preferSketchChain)
{
    SmartTubeSnapHit hit;
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!rayO.allFinite() || !rayDRaw.allFinite() || rayDRaw.norm() <= 1e-9) return hit;
    const Eigen::Vector3d rayD = rayDRaw.normalized();

    // Tier 3 fast-path when explicitly in Sketch Chain mode: pick any sketch line
    if (preferSketchChain && doc) {
        double bestDist = 25.0;
        for (const auto* sk : doc->sketches()) {
            if (!sk) continue;
            const auto segs = TubeCAD::TubeCore::TubeSectionProfileBuilder::extractSegmentsFromSketch(*sk);
            for (const auto& seg : segs) {
                Eigen::Vector3d segPt; double rt = -1.0;
                const double d = distSegmentToRay(seg.start, seg.end, rayO, rayD, segPt, rt);
                if (d < bestDist && rt > 0.0) {
                    bestDist = d;
                    hit = {true, segPt, sk->id(), QStringLiteral("Sketch Chain")};
                }
            }
        }
        if (hit.valid) return hit;
    }

    // Tier 1: Tube Endpoints & Origin / Datum Points (<= 16 mm ray distance)
    {
        double bestDist = 16.0;
        auto testPt = [&](const Eigen::Vector3d& p, const QString& tag) {
            double rt = -1.0;
            const double d = distPointToRay(p, rayO, rayD, rt);
            if (d < bestDist && rt > 0.0) {
                bestDist = d;
                hit = {true, p, -1, tag};
            }
        };
        testPt(Eigen::Vector3d::Zero(), QStringLiteral("Origin"));
        if (session) {
            for (const auto& m : session->assembly.members()) {
                if (hiddenMemberIds.count(m.id)) continue;
                if (m.kind == TubeCAD::TubeCore::TubeMemberKind::CutWeldMember) {
                    testPt(m.cutWeldSpec.startPoint, QStringLiteral("Tube Endpoint"));
                    testPt(m.cutWeldSpec.endPoint, QStringLiteral("Tube Endpoint"));
                } else if (!m.bentSpec.piPoints.empty()) {
                    testPt(m.bentSpec.piPoints.front(), QStringLiteral("Tube Endpoint"));
                    testPt(m.bentSpec.piPoints.back(), QStringLiteral("Tube Endpoint"));
                }
            }
        }
        if (hit.valid) return hit;
    }

    // Tier 2: Existing Tube Centerline Axes (snap right onto centerline)
    if (session) {
        double bestDist = 18.0;
        for (const auto& m : session->assembly.members()) {
            if (hiddenMemberIds.count(m.id)) continue;
            if (m.kind == TubeCAD::TubeCore::TubeMemberKind::CutWeldMember) {
                Eigen::Vector3d segPt; double rt = -1.0;
                const double d = distSegmentToRay(m.cutWeldSpec.startPoint, m.cutWeldSpec.endPoint, rayO, rayD, segPt, rt);
                if (d < bestDist && rt > 0.0) {
                    bestDist = d;
                    hit = {true, segPt, -1, QStringLiteral("Tube Axis")};
                }
            }
        }
        if (hit.valid) return hit;
    }

    // Tier 3: 2D Sketch Vertices & Lines
    if (doc) {
        double bestDist = 14.0;
        for (const auto* sk : doc->sketches()) {
            if (!sk) continue;
            const auto segs = TubeCAD::TubeCore::TubeSectionProfileBuilder::extractSegmentsFromSketch(*sk);
            for (const auto& seg : segs) {
                double rt = -1.0;
                if (const double d0 = distPointToRay(seg.start, rayO, rayD, rt); d0 < bestDist) {
                    bestDist = d0; hit = {true, seg.start, sk->id(), QStringLiteral("Sketch Vertex")};
                }
                if (const double d1 = distPointToRay(seg.end, rayO, rayD, rt); d1 < bestDist) {
                    bestDist = d1; hit = {true, seg.end, sk->id(), QStringLiteral("Sketch Vertex")};
                }
            }
        }
        if (hit.valid) return hit;
    }

    // Tier 4: B-Rep Solid Vertex / Circular Arc Center / Edge via SolidRaycastHelper
    if (doc) {
        double bestPerp = 15.0;
        for (const auto& body : doc->bodyRegistry().activeBodies()) {
            if (body.shape.IsNull()) continue;
            BRepEdgeOrVertexRayHit evHit;
            if (raycastSolidEdgeOrVertex(body.shape, rayO, rayD, bestPerp, std::numeric_limits<double>::max(),
                                         body.bodyId, body.lastFeatureId, 0, nullptr, true, true, true, evHit) &&
                evHit.hit && evHit.perpDistMm < bestPerp) {
                bestPerp = evHit.perpDistMm;
                hit = {true, evHit.pointWorld, -1, QStringLiteral("B-Rep Snap")};
            }
        }
        if (hit.valid) return hit;
    }

    // Tier 5: Raw STL Scan BVH Raycast (transformed into aligned World coordinates)
    if (session && session->scanState && session->scanState->bvh && !session->scanState->bvh->empty()) {
        const Eigen::Matrix4d& T = session->scanState->transform.alignmentMatrix;
        const Eigen::Matrix4d Tinv = T.inverse();
        const Eigen::Vector3d rawO = (Tinv * Eigen::Vector4d(rayO.x(), rayO.y(), rayO.z(), 1.0)).head<3>();
        const Eigen::Vector3d rawD = (Tinv.block<3, 3>(0, 0) * rayD).normalized();
        TubeCAD::Scan::RayHit sHit;
        if (session->scanState->bvh->raycast(rawO, rawD, sHit)) {
            const Eigen::Vector3d worldPt = (T * Eigen::Vector4d(sHit.position.x(), sHit.position.y(), sHit.position.z(), 1.0)).head<3>();
            return {true, worldPt, -1, QStringLiteral("STL Scan")};
        }
    }

    // Tier 6: Default XY Working Plane (z = 0) fallback
    if (std::abs(rayD.z()) > 1e-6) {
        const double t = -rayO.z() / rayD.z();
        if (t > 0.0) {
            return {true, rayO + t * rayD, -1, QStringLiteral("Work Plane")};
        }
    }
#else
    Q_UNUSED(rayO); Q_UNUSED(rayDRaw); Q_UNUSED(session); Q_UNUSED(doc);
    Q_UNUSED(hiddenMemberIds); Q_UNUSED(preferSketchChain);
#endif
    return hit;
}

bool openEditTubeMemberCard(TubeFrameController* controller, int memberId)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!controller || !controller->session() || memberId <= 0) return false;
    const auto* m = controller->session()->assembly.member(memberId);
    if (!m) return false;

    if (m->kind == TubeCAD::TubeCore::TubeMemberKind::BentTube) {
        const auto specCopy = m->bentSpec;
        if (!controller->activateTool(QStringLiteral("tube.bent_tube"))) return false;
        if (auto* tool = dynamic_cast<TubeCAD::App::BentTubeTool*>(controller->coordinator()->activeTool())) {
            tool->enterEditMode(memberId, specCopy);
            controller->rebindActiveToolCard();
            return true;
        }
    } else {
        const auto specCopy = m->cutWeldSpec;
        if (!controller->activateTool(QStringLiteral("tube.cut_weld"))) return false;
        if (auto* tool = dynamic_cast<TubeCAD::App::CutWeldTubeTool*>(controller->coordinator()->activeTool())) {
            tool->enterEditMode(memberId, specCopy);
            controller->rebindActiveToolCard();
            return true;
        }
    }
#else
    Q_UNUSED(controller); Q_UNUSED(memberId);
#endif
    return false;
}

void showBentTubeYbcDialog(QWidget* parentWidget, const TubeCAD::TubeCore::TubeFrameMember& member)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    QDialog dlg(parentWidget);
    dlg.setWindowTitle(QObject::tr("CNC Bend Table (YBC / LRA) \u2014 %1").arg(member.name()));
    dlg.resize(540, 320);
    auto* lay = new QVBoxLayout(&dlg);
    lay->addWidget(new QLabel(QObject::tr("OD: %1 mm | Wall: %2 mm | CLR: %3 mm | Developed Length: %4 mm")
        .arg(member.bentSpec.outerDiameterMm, 0, 'f', 1)
        .arg(member.bentSpec.wallThicknessMm, 0, 'f', 1)
        .arg(member.bentSpec.clrMm, 0, 'f', 1)
        .arg(member.bentValidation.totalDevelopedLengthMm, 0, 'f', 1), &dlg));

    const auto& ybc = member.bentValidation.ybcTable;
    auto* table = new QTableWidget(static_cast<int>(ybc.size()), 5, &dlg);
    table->setHorizontalHeaderLabels({
        QObject::tr("Bend #"), QObject::tr("Y Feed (mm)"), QObject::tr("B Rotate (\u00B0)"),
        QObject::tr("C Bend (\u00B0)"), QObject::tr("CLR (mm)")
    });
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    for (int r = 0; r < static_cast<int>(ybc.size()); ++r) {
        const auto& rec = ybc[static_cast<std::size_t>(r)];
        auto cell = [](const QString& t) {
            auto* it = new QTableWidgetItem(t);
            it->setFlags(it->flags() & ~Qt::ItemIsEditable);
            it->setTextAlignment(Qt::AlignCenter);
            return it;
        };
        table->setItem(r, 0, cell(QString::number(rec.bendIndex)));
        table->setItem(r, 1, cell(QString::number(rec.feedY_mm, 'f', 2)));
        table->setItem(r, 2, cell(QString::number(rec.rotateB_deg, 'f', 2)));
        table->setItem(r, 3, cell(QString::number(rec.bendC_deg, 'f', 2)));
        table->setItem(r, 4, cell(QString::number(rec.clr_mm, 'f', 1)));
    }
    lay->addWidget(table, 1);
    auto* btns = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    QObject::connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::accept);
    lay->addWidget(btns);
    dlg.exec();
#else
    Q_UNUSED(parentWidget); Q_UNUSED(member);
#endif
}

void showTubeMemberContextMenu(
    TubeFrameController* controller,
    UnifiedShopExportController* exportController,
    int memberId,
    const QPoint& globalPos,
    QWidget* parentWidget)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!controller || !controller->session()) return;
    const auto* m = controller->session()->assembly.member(memberId);
    if (!m) return;

    QMenu menu(parentWidget);
    menu.addAction(QObject::tr("Edit Tube\u2026"), [controller, memberId]() {
        openEditTubeMemberCard(controller, memberId);
    });
    if (m->kind == TubeCAD::TubeCore::TubeMemberKind::BentTube) {
        menu.addAction(QObject::tr("View YBC Bend Table\u2026"), [controller, memberId, parentWidget]() {
            if (controller && controller->session()) {
                if (const auto* cur = controller->session()->assembly.member(memberId)) {
                    showBentTubeYbcDialog(parentWidget, *cur);
                }
            }
        });
    }
    if (m->hasNotch) {
        menu.addAction(QObject::tr("Clear Notches"), [controller, memberId]() {
            if (controller && controller->session()) {
                controller->session()->assembly.clearNotch(memberId);
                controller->session()->notifyAssemblyChanged();
            }
        });
    }
    if (exportController) {
        menu.addAction(QObject::tr("Export Tube STEP\u2026"), [exportController, memberId]() {
            exportController->setSelectedTubeMemberId(memberId);
            exportController->exportSelectedStraightTubeUnified();
        });
    }
    menu.addSeparator();
    menu.addAction(QObject::tr("Delete Tube"), [controller, memberId]() {
        if (controller) controller->deleteTubeMemberUndoable(memberId);
    });
    menu.exec(globalPos);
#else
    Q_UNUSED(controller); Q_UNUSED(exportController); Q_UNUSED(memberId);
    Q_UNUSED(globalPos); Q_UNUSED(parentWidget);
#endif
}

void registerTubeFrameTools(
    TubeCAD::App::CommandRegistry& registry,
    std::shared_ptr<TubeCAD::App::TubeToolSession> s)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    registry.registerTool([s]() { return std::make_unique<TubeCAD::App::BentTubeTool>(s); });
    registry.registerTool([s]() { return std::make_unique<TubeCAD::App::CutWeldTubeTool>(s); });
    registry.registerTool([s]() { return std::make_unique<TubeCAD::App::QuickNotchTool>(s); });
    registry.registerTool([s]() { return std::make_unique<TubeCAD::App::AutoNotchAllTool>(s); });
    registry.registerTool([s]() { return std::make_unique<TubeCAD::App::CornerGussetTool>(s); });
    registry.registerTool([s]() { return std::make_unique<TubeCAD::App::TubeTabAndSlotTool>(s); });
    registry.registerTool([s]() { return std::make_unique<TubeCAD::App::TubeEndCapTool>(s); });
    registry.registerTool([s]() { return std::make_unique<TubeCAD::App::MirrorTubeTool>(s); });
    registry.registerTool([s]() { return std::make_unique<TubeCAD::App::WeldingJigTool>(s); });
    registry.registerTool([s]() { return std::make_unique<TubeCAD::App::TubeDfmCheckTool>(s); });
#else
    Q_UNUSED(registry); Q_UNUSED(s);
#endif
}

int raycastTubeAssemblyMember(
    const TubeCAD::App::TubeToolSession* session,
    const std::unordered_set<int>& hiddenMemberIds,
    const Eigen::Vector3d& rayO,
    const Eigen::Vector3d& unitD,
    Eigen::Vector3d& outHitPt,
    QString& outName)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!session) return -1;
    int bestMemberId = -1;
    double bestT = std::numeric_limits<double>::infinity();
    for (const auto& m : session->assembly.members()) {
        if (hiddenMemberIds.count(m.id) || m.activeShape().IsNull()) continue;
        double hitT = 0.0;
        Eigen::Vector3d hitPt, hitN;
        if (raycastSolidBody(m.activeShape(), rayO, unitD, hitT, hitPt, hitN) && hitT < bestT) {
            bestT = hitT;
            bestMemberId = m.id;
            outHitPt = hitPt;
            outName = m.name();
        }
    }
    return bestMemberId;
#else
    Q_UNUSED(session); Q_UNUSED(hiddenMemberIds); Q_UNUSED(rayO);
    Q_UNUSED(unitD); Q_UNUSED(outHitPt); Q_UNUSED(outName);
    return -1;
#endif
}

bool deleteTubeMemberUndoableOp(
    std::shared_ptr<TubeCAD::App::TubeToolSession> session,
    QUndoStack* undoStack,
    int memberId)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!session) return false;
    const auto* m = session->assembly.member(memberId);
    if (!m) return false;
    class DeleteTubeMemberCmd final : public QUndoCommand {
    public:
        DeleteTubeMemberCmd(std::shared_ptr<TubeCAD::App::TubeToolSession> s, TubeCAD::TubeCore::TubeFrameMember snap)
            : QUndoCommand(QStringLiteral("Delete Tube %1").arg(snap.name()))
            , m_session(std::move(s)), m_snap(std::move(snap)) {}
        void redo() override {
            if (!m_session) return;
            m_session->assembly.removeMember(m_snap.id);
            m_session->notifyAssemblyChanged();
        }
        void undo() override {
            if (!m_session) return;
            if (m_snap.kind == TubeCAD::TubeCore::TubeMemberKind::BentTube) m_session->assembly.addBentTube(m_snap.bentSpec);
            else m_session->assembly.addCutWeldMember(m_snap.cutWeldSpec);
            if (m_snap.hasNotch && !m_snap.notchedShape.IsNull()) m_session->assembly.setNotchedShape(m_snap.id, m_snap.notchedShape);
            m_session->notifyAssemblyChanged();
        }
    private:
        std::shared_ptr<TubeCAD::App::TubeToolSession> m_session;
        TubeCAD::TubeCore::TubeFrameMember m_snap;
    };
    auto cmd = std::make_unique<DeleteTubeMemberCmd>(std::move(session), *m);
    if (undoStack) undoStack->push(cmd.release());
    else cmd->redo();
    return true;
#else
    Q_UNUSED(session); Q_UNUSED(undoStack); Q_UNUSED(memberId);
    return false;
#endif
}

} // namespace TubeCAD::AppShell
