// src/app/ToolFirstWorkflowCoordinator.cpp
// Decoupled SOLIDWORKS Tool-First FSM (no dead-end NO_SKETCH error) + Open Contour Gap Magnifier & 1-Click Close.
#include "ToolFirstWorkflowCoordinator.h"

#include "SketchGapMagnifierOverlay.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SketchBasedFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <QTimer>
#include <unordered_set>

ToolFirstWorkflowCoordinator::ToolFirstWorkflowCoordinator(Hooks hooks, QObject* parent)
    : QObject(parent)
    , m_hooks(std::move(hooks))
{
    if (m_hooks.gapOverlay) {
        connect(m_hooks.gapOverlay, &SketchGapMagnifierOverlay::closeGapsRequested,
                this, &ToolFirstWorkflowCoordinator::closeAllGapsUndoable);
    }
}

void ToolFirstWorkflowCoordinator::applyTheme(bool dark)
{
    if (m_hooks.gapOverlay) m_hooks.gapOverlay->applyTheme(dark);
}

QString ToolFirstWorkflowCoordinator::displayNameForSolidCommand(const QString& cmdId)
{
    if (cmdId == QLatin1String("part.extrude")) return QStringLiteral("Extruded Boss");
    if (cmdId == QLatin1String("part.cut_extrude")) return QStringLiteral("Extruded Cut");
    if (cmdId == QLatin1String("part.revolve")) return QStringLiteral("Revolved Boss");
    return cmdId;
}

TubeCAD::Model::Sketch* ToolFirstWorkflowCoordinator::findUnconsumedClosedSketch(
    const TubeCAD::Model::PartDocument* doc)
{
    if (!doc) return nullptr;
    std::unordered_set<int> consumedSketchIds;
    for (const auto* feat : doc->features()) {
        if (!feat || feat->isSuppressed()) continue;
        if (const auto* sbf = dynamic_cast<const TubeCAD::Model::SketchBasedFeature*>(feat)) {
            if (const auto* sk = sbf->sketch()) consumedSketchIds.insert(sk->id());
        }
    }
    TubeCAD::Model::Sketch* latest = nullptr;
    for (auto* sk : doc->sketches()) {
        if (!sk || consumedSketchIds.count(sk->id()) != 0) continue;
        if (!sk->closedProfiles().empty()) latest = sk;
    }
    return latest;
}

void ToolFirstWorkflowCoordinator::cancelPendingSolidCommand()
{
    if (m_pendingSolidCommand.isEmpty() && m_armedSketchId < 0) return;
    m_pendingSolidCommand.clear();
    m_armedSketchId = -1;
    emit pendingCommandChanged(QString());
}

bool ToolFirstWorkflowCoordinator::invokeSolidFeatureCommand(const QString& solidCommandId)
{
    if (solidCommandId.isEmpty()) return false;

    if (m_hooks.currentSketch && m_hooks.currentSketch() != nullptr) {
        return finishSketchAndLaunchFeature(solidCommandId);
    }

    // Decision #3: if an unconsumed closed sketch already exists, launch the 3D solid tool directly!
    if (auto* readySk = findUnconsumedClosedSketch(m_hooks.partDocument)) {
        cancelPendingSolidCommand();
        return m_hooks.activateSolidToolForSketch
            ? m_hooks.activateSolidToolForSketch(solidCommandId, readySk->id())
            : false;
    }

    // Tool-First: arm pending 3D command & prompt for Plane/Face with ZERO NO_SKETCH dead-end error!
    m_pendingSolidCommand = solidCommandId;
    m_armedSketchId = -1;
    emit pendingCommandChanged(m_pendingSolidCommand);

    const QString label = displayNameForSolidCommand(solidCommandId);
    emit statusMessage(QStringLiteral("%1: select a plane or planar solid face to sketch on (Esc to cancel).").arg(label));
    if (m_hooks.setPromptText) {
        m_hooks.setPromptText(QStringLiteral("%1: click a Reference Plane or Flat Face to sketch profile").arg(label));
    }
    if (m_hooks.startNewSketchPlaneSelection) m_hooks.startNewSketchPlaneSelection();
    return true;
}

bool ToolFirstWorkflowCoordinator::finishSketchAndLaunchFeature(const QString& solidCommandId)
{
    auto* sk = m_hooks.currentSketch ? m_hooks.currentSketch() : nullptr;
    if (!sk) return invokeSolidFeatureCommand(solidCommandId);

    const auto rep = TubeCAD::Model::SketchGapDiagnostics::diagnoseOpenContours(*sk);
    if (rep.closedProfileCount == 0 && rep.nonConstructionCurveCount >= 1) {
        m_pendingSolidCommand = solidCommandId;
        m_armedSketchId = sk->id();
        emit pendingCommandChanged(m_pendingSolidCommand);
        if (m_hooks.gapOverlay) {
            m_hooks.gapOverlay->showMagnifierAlert(rep, displayNameForSolidCommand(solidCommandId));
        }
        emit statusMessage(QStringLiteral("%1 requires a closed profile — open gaps magnified.")
                               .arg(displayNameForSolidCommand(solidCommandId)));
        return false;
    }

    cancelPendingSolidCommand();
    const int skId = sk->id();
    if (m_hooks.closeCurrentSketch) m_hooks.closeCurrentSketch();
    return m_hooks.activateSolidToolForSketch
        ? m_hooks.activateSolidToolForSketch(solidCommandId, skId)
        : false;
}

void ToolFirstWorkflowCoordinator::checkAndMagnifyGaps()
{
    auto* sk = m_hooks.currentSketch ? m_hooks.currentSketch() : nullptr;
    if (!sk) {
        emit statusMessage(QStringLiteral("Open a 2D Sketch first to inspect contour gaps."));
        return;
    }
    const auto rep = TubeCAD::Model::SketchGapDiagnostics::diagnoseOpenContours(*sk);
    if (!rep.hasIssues()) {
        if (m_hooks.gapOverlay) m_hooks.gapOverlay->dismissMagnifierAlert();
        emit statusMessage(QStringLiteral("Sketch contour is clean & watertight (%1 closed profile%2).")
                               .arg(rep.closedProfileCount)
                               .arg(rep.closedProfileCount == 1 ? QString() : QStringLiteral("s")));
        return;
    }
    if (m_hooks.gapOverlay) m_hooks.gapOverlay->showMagnifierAlert(rep);
    emit statusMessage(QStringLiteral("Detected %1 micro-gap(s) and %2 open endpoint(s).")
                           .arg(rep.microGaps.size()).arg(rep.openEndpoints.size()));
}

bool ToolFirstWorkflowCoordinator::closeAllGapsUndoable()
{
    auto* sk = m_hooks.currentSketch ? m_hooks.currentSketch() : nullptr;
    if (!sk) return false;

    TubeCAD::Model::CloseGapsResult result;
    if (m_hooks.runUndoableSketchMutation) {
        m_hooks.runUndoableSketchMutation(
            QStringLiteral("Close Sketch Gaps"),
            [&result](TubeCAD::Model::Sketch& s) {
                result = TubeCAD::Model::SketchGapDiagnostics::closeAllGaps(s);
                return result.success;
            });
    } else {
        result = TubeCAD::Model::SketchGapDiagnostics::closeAllGaps(*sk);
    }

    if (m_hooks.refreshSketchVisuals) m_hooks.refreshSketchVisuals();
    refreshPassiveDots();

    if (!result.success) {
        emit statusMessage(QStringLiteral("No auto-closable gaps within 2.0 mm were found."));
        return false;
    }

    if (m_hooks.gapOverlay) m_hooks.gapOverlay->dismissMagnifierAlert();
    emit statusMessage(QStringLiteral("Closed %1 gap(s) (%2 profile(s) now watertight).")
                           .arg(result.closedGapCount).arg(result.closedProfilesAfter));

    if (!m_pendingSolidCommand.isEmpty() && result.closedProfilesAfter > 0) {
        const QString cmd = m_pendingSolidCommand;
        finishSketchAndLaunchFeature(cmd);
    }
    return true;
}

void ToolFirstWorkflowCoordinator::refreshPassiveDots()
{
    if (m_hooks.gapOverlay) m_hooks.gapOverlay->refreshPassiveDots();
}

void ToolFirstWorkflowCoordinator::onPendingPlaneSelectionChanged(bool pending)
{
    if (!pending && !m_pendingSolidCommand.isEmpty()) {
        QTimer::singleShot(0, this, [this]() {
            const bool inSketch = m_hooks.currentSketch && m_hooks.currentSketch() != nullptr;
            const bool stillPending = m_hooks.isPendingPlaneSelection && m_hooks.isPendingPlaneSelection();
            if (!inSketch && !stillPending) cancelPendingSolidCommand();
        });
    }
}

void ToolFirstWorkflowCoordinator::onSketchModeEntered()
{
    auto* sk = m_hooks.currentSketch ? m_hooks.currentSketch() : nullptr;
    if (!sk) return;
    if (!m_pendingSolidCommand.isEmpty()) {
        m_armedSketchId = sk->id();
        emit statusMessage(QStringLiteral("Sketch active for %1 — draw closed profile then click Exit Sketch.")
                               .arg(displayNameForSolidCommand(m_pendingSolidCommand)));
    }
    refreshPassiveDots();
}

void ToolFirstWorkflowCoordinator::onSketchModeExited()
{
    if (m_hooks.gapOverlay) m_hooks.gapOverlay->clearAll();
    if (m_pendingSolidCommand.isEmpty() || m_reopeningForGapFix) return;

    auto* sk = (m_hooks.partDocument && m_armedSketchId >= 0)
        ? m_hooks.partDocument->sketch(m_armedSketchId) : nullptr;
    if (!sk) {
        cancelPendingSolidCommand();
        return;
    }

    const auto rep = TubeCAD::Model::SketchGapDiagnostics::diagnoseOpenContours(*sk);
    if (rep.closedProfileCount > 0) {
        const QString cmd = m_pendingSolidCommand;
        const int skId = sk->id();
        cancelPendingSolidCommand();
        if (m_hooks.activateSolidToolForSketch) m_hooks.activateSolidToolForSketch(cmd, skId);
        return;
    }

    if (rep.nonConstructionCurveCount >= 2 && m_hooks.reopenSketchForEdit) {
        m_reopeningForGapFix = true;
        m_hooks.reopenSketchForEdit(sk);
        m_reopeningForGapFix = false;
        if (m_hooks.gapOverlay) {
            m_hooks.gapOverlay->showMagnifierAlert(rep, displayNameForSolidCommand(m_pendingSolidCommand));
        }
        emit statusMessage(QStringLiteral("Contour is still open — fix highlighted gaps or click Close Gaps."));
        return;
    }

    cancelPendingSolidCommand();
}
