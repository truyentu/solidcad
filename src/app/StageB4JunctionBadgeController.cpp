// src/app/StageB4JunctionBadgeController.cpp
// Stage B-4 (B4-05): Undoable 3D Junction Badge edits (Swap / Mode / Gap / Remove) + live camera projection sync.
#include "StageB4JunctionBadgeController.h"

#include "FusionShellController.h"
#include "TubeFrameController.h"
#include "viewer/TubeJunctionBadgeOverlay.h"
#include "viewer/VTKViewerWidget.h"

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <tube/TubeToolSession.h>

#include <QEvent>
#include <QUndoCommand>
#include <QUndoStack>

#include <cmath>
#include <utility>
#include <vector>
#endif

namespace TubeCAD::AppShell {

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
namespace {

class MutateNotchJointsCommand : public QUndoCommand {
public:
    MutateNotchJointsCommand(
        std::shared_ptr<TubeCAD::App::TubeToolSession> session,
        std::vector<TubeCAD::TubeCore::NotchJointSpec> beforeJoints,
        std::vector<TubeCAD::TubeCore::NotchJointSpec> afterJoints,
        std::vector<int> affectedMemberIds,
        const QString& text)
        : QUndoCommand(text)
        , m_session(std::move(session))
        , m_before(std::move(beforeJoints))
        , m_after(std::move(afterJoints))
        , m_affected(std::move(affectedMemberIds))
    {}

    void redo() override { apply(m_after); }
    void undo() override { apply(m_before); }

private:
    void apply(const std::vector<TubeCAD::TubeCore::NotchJointSpec>& joints)
    {
        if (!m_session) return;
        for (int id : m_affected) m_session->assembly.clearNotch(id);
        m_session->assembly.setNotchJoints(joints);
        m_session->assembly.recomputeNotchJoints();
        m_session->notifyAssemblyChanged();
    }

    std::shared_ptr<TubeCAD::App::TubeToolSession> m_session;
    std::vector<TubeCAD::TubeCore::NotchJointSpec> m_before;
    std::vector<TubeCAD::TubeCore::NotchJointSpec> m_after;
    std::vector<int> m_affected;
};

} // namespace
#endif

StageB4JunctionBadgeController::StageB4JunctionBadgeController(Deps deps, QObject* parent)
    : QObject(parent)
    , m_deps(std::move(deps))
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_deps.vtkWidget) return;
    m_badge = new TubeJunctionBadgeOverlay(m_deps.vtkWidget);
    m_deps.vtkWidget->installEventFilter(this);

    connect(m_badge, &TubeJunctionBadgeOverlay::swapRequested, this, [this](int jid) {
        applyJointEdit(jid, QStringLiteral("swap"));
    });
    connect(m_badge, &TubeJunctionBadgeOverlay::cycleModeRequested, this, [this](int jid) {
        applyJointEdit(jid, QStringLiteral("mode"));
    });
    connect(m_badge, &TubeJunctionBadgeOverlay::cycleGapRequested, this, [this](int jid) {
        applyJointEdit(jid, QStringLiteral("gap"));
    });
    connect(m_badge, &TubeJunctionBadgeOverlay::removeRequested, this, [this](int jid) {
        applyJointEdit(jid, QStringLiteral("remove"));
    });

    if (m_deps.fusionShell) {
        m_badge->applyTheme(m_deps.fusionShell->currentThemeDisplayName().contains(QStringLiteral("Dark"), Qt::CaseInsensitive));
        connect(m_deps.fusionShell, &FusionShellController::themeDisplayUpdated,
                this, [this](const QString& themeName) {
            if (m_badge) m_badge->applyTheme(themeName.contains(QStringLiteral("Dark"), Qt::CaseInsensitive));
        });
        connect(m_deps.fusionShell, &FusionShellController::viewportResized,
                this, [this](const QRect&) {
            if (m_badge && m_badge->isVisible()) m_badge->updateProjection();
        });
        if (auto* browser = m_deps.fusionShell->sceneBrowser()) {
            connect(browser, &TubeCAD::UI::SceneBrowserPanel::itemSelected,
                    this, [this](const QString& itemId) {
                if (itemId.startsWith(QLatin1String("tubeframe_"))) {
                    bool ok = false;
                    const int mid = itemId.mid(10).toInt(&ok);
                    m_selectedMemberId = ok ? mid : -1;
                } else {
                    m_selectedMemberId = -1;
                }
                refreshBadge();
            });
        }
    }

    if (m_deps.tubeFrameController) {
        connect(m_deps.tubeFrameController, &TubeFrameController::assemblyUpdated,
                this, &StageB4JunctionBadgeController::refreshBadge);
        if (auto* coord = m_deps.tubeFrameController->coordinator()) {
            connect(coord, &TubeCAD::App::InteractionCoordinator::activeToolChanged,
                    this, [this](const QString&) { refreshBadge(); });
        }
    }
#endif
}

bool StageB4JunctionBadgeController::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_deps.vtkWidget && m_badge && m_badge->isVisible() && event) {
        const auto t = event->type();
        if (t == QEvent::Resize || t == QEvent::MouseButtonRelease || t == QEvent::Wheel || t == QEvent::MouseMove) {
            m_badge->updateProjection();
        }
    }
    return QObject::eventFilter(watched, event);
}

void StageB4JunctionBadgeController::refreshBadge()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_badge) return;
    if (!m_deps.tubeFrameController || !m_deps.tubeFrameController->session() ||
        m_deps.tubeFrameController->hasActiveTool() || m_selectedMemberId <= 0) {
        m_badge->dismiss();
        return;
    }
    const auto joints = m_deps.tubeFrameController->session()->assembly.notchJointsForMember(m_selectedMemberId);
    if (joints.empty()) {
        m_badge->dismiss();
        return;
    }
    // Prefer a joint where selected member is the branch, otherwise first joint
    const TubeCAD::TubeCore::NotchJointSpec* chosen = &joints.front();
    for (const auto& j : joints) {
        if (j.branchMemberId == m_selectedMemberId) { chosen = &j; break; }
    }
    m_badge->showForJoint(*chosen, static_cast<int>(joints.size()));
#endif
}

void StageB4JunctionBadgeController::applyJointEdit(int jointId, const QString& action)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_deps.tubeFrameController || !m_deps.tubeFrameController->session()) return;
    auto session = m_deps.tubeFrameController->session();
    const auto* orig = session->assembly.notchJoint(jointId);
    if (!orig) return;

    auto before = session->assembly.notchJoints();
    auto after = before;
    std::vector<int> affected = {orig->branchMemberId, orig->headerMemberId};
    QString cmdLabel;

    if (action == QLatin1String("remove")) {
        after.erase(std::remove_if(after.begin(), after.end(),
            [jointId](const auto& j) { return j.jointId == jointId; }), after.end());
        cmdLabel = QStringLiteral("Remove Notch Joint #%1").arg(jointId);
    } else {
        for (auto& j : after) {
            if (j.jointId != jointId) continue;
            if (action == QLatin1String("swap")) {
                std::swap(j.branchMemberId, j.headerMemberId);
                cmdLabel = QStringLiteral("Swap Notch Joint #%1 Branch/Header").arg(jointId);
            } else if (action == QLatin1String("mode")) {
                if (j.mode == TubeCAD::TubeCore::NotchJointMode::CopeLaserId) j.mode = TubeCAD::TubeCore::NotchJointMode::CopeLaserOd;
                else if (j.mode == TubeCAD::TubeCore::NotchJointMode::CopeLaserOd) j.mode = TubeCAD::TubeCore::NotchJointMode::Miter;
                else j.mode = TubeCAD::TubeCore::NotchJointMode::CopeLaserId;
                cmdLabel = QStringLiteral("Change Notch Joint #%1 Mode").arg(jointId);
            } else if (action == QLatin1String("gap")) {
                if (j.weldGapMm < 0.25) j.weldGapMm = 0.5;
                else if (j.weldGapMm < 0.75) j.weldGapMm = 1.0;
                else j.weldGapMm = 0.0;
                cmdLabel = QStringLiteral("Set Notch Joint #%1 Weld Gap to %2 mm").arg(jointId).arg(j.weldGapMm, 0, 'f', 1);
            }
            break;
        }
    }

    auto cmd = std::make_unique<MutateNotchJointsCommand>(
        session, std::move(before), std::move(after), std::move(affected), cmdLabel);
    if (m_deps.undoStack) {
        m_deps.undoStack->push(cmd.release());
    } else {
        cmd->redo();
    }
    refreshBadge();
    emitStatus(cmdLabel);
#else
    Q_UNUSED(jointId); Q_UNUSED(action);
#endif
}

void StageB4JunctionBadgeController::emitStatus(const QString& msg) const
{
    if (m_deps.statusCallback && !msg.isEmpty()) m_deps.statusCallback(msg);
}

} // namespace TubeCAD::AppShell
