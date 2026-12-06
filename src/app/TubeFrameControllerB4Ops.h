// src/app/TubeFrameControllerB4Ops.h
// Stage B-4 helpers for TubeFrameController: F6 guard, 6-tier Smart Snap, Edit Tube, RMB menu & YBC viewer.
#pragma once

#include <Eigen/Core>
#include <QPoint>
#include <QString>

#include <memory>
#include <unordered_set>

class QWidget;
class QUndoStack;
class TubeFrameController;

namespace TubeCAD::App {
class CommandRegistry;
struct TubeToolSession;
}
namespace TubeCAD::Model {
class PartDocument;
}
namespace TubeCAD::TubeCore {
struct TubeFrameMember;
}

namespace TubeCAD::AppShell {

class UnifiedShopExportController;

struct SmartTubeSnapHit {
    bool valid = false;
    Eigen::Vector3d pointWorld = Eigen::Vector3d::Zero();
    int pickedSketchId = -1;
    QString snapSourceLabel;
};

// F6 Guard: only tube-picking commands may receive sidebar member pre-selection.
bool shouldAcceptTubeMemberPick(const QString& activeCommandId);

// Returns true when a property change alters the tool's dynamic PropertySchema fields.
bool needsTubeSchemaRebind(const QString& activeCommandId, const QString& propertyKey);

// Compact "Name | Badge" label split by ModernShellHelpers into DualZoneSidebarPanel TubeCutList rows.
QString formatCompactTubeSidebarLabel(const TubeCAD::TubeCore::TubeFrameMember& member);

// 6-Tier Smart Multi-Domain Snap for Bent Tube / Cut-Weld ray picks.
SmartTubeSnapHit resolveSmartTubeSnapPoint(
    const Eigen::Vector3d& rayOrigin,
    const Eigen::Vector3d& rayDir,
    const TubeCAD::App::TubeToolSession* session,
    const TubeCAD::Model::PartDocument* doc,
    const std::unordered_set<int>& hiddenMemberIds,
    bool preferSketchChain);

// Opens BentTubeTool or CutWeldTubeTool in Edit Mode for an existing member ID.
bool openEditTubeMemberCard(TubeFrameController* controller, int memberId);

// Shows RMB context menu for a tubeframe_<id> row in DualZoneSidebarPanel / SceneBrowserPanel.
void showTubeMemberContextMenu(
    TubeFrameController* controller,
    UnifiedShopExportController* exportController,
    int memberId,
    const QPoint& globalPos,
    QWidget* parentWidget);

// Shows read-only CNC YBC Bend Table dialog for a BentTube member.
void showBentTubeYbcDialog(
    QWidget* parentWidget,
    const TubeCAD::TubeCore::TubeFrameMember& member);

// Registers all TubeFrame tools into CommandRegistry (keeps TubeFrameController.cpp compact).
void registerTubeFrameTools(
    TubeCAD::App::CommandRegistry& registry,
    std::shared_ptr<TubeCAD::App::TubeToolSession> session);

// Raycasts active tube members for tube-picking tools (returns memberId > 0 on hit).
int raycastTubeAssemblyMember(
    const TubeCAD::App::TubeToolSession* session,
    const std::unordered_set<int>& hiddenMemberIds,
    const Eigen::Vector3d& rayOrigin,
    const Eigen::Vector3d& unitDir,
    Eigen::Vector3d& outHitPt,
    QString& outName);

// Undoable removal of a tube member from TubeFrameAssembly.
bool deleteTubeMemberUndoableOp(
    std::shared_ptr<TubeCAD::App::TubeToolSession> session,
    QUndoStack* undoStack,
    int memberId);

} // namespace TubeCAD::AppShell
