// src/app/ToolFirstWorkflowCoordinator.h
// Layer 4 decoupled SOLIDWORKS Tool-First FSM (Extrude/Cut/Revolve -> Select Plane -> Sketch -> Auto-launch 3D) & Gap Magnifier.
#pragma once

#include <TubeCAD/Model/Sketch/SketchGapDiagnostics.h>

#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class SketchGapMagnifierOverlay;

namespace TubeCAD::Model {
class PartDocument;
class Sketch;
}

class ToolFirstWorkflowCoordinator : public QObject
{
    Q_OBJECT

public:
    struct Hooks {
        QPointer<TubeCAD::Model::PartDocument> partDocument;
        QPointer<SketchGapMagnifierOverlay> gapOverlay;
        std::function<TubeCAD::Model::Sketch*()> currentSketch;
        std::function<bool()> isPendingPlaneSelection;
        std::function<void()> startNewSketchPlaneSelection;
        std::function<void()> closeCurrentSketch;
        std::function<void(TubeCAD::Model::Sketch*)> reopenSketchForEdit;
        std::function<bool(const QString& cmdId, int sketchId)> activateSolidToolForSketch;
        std::function<bool(const QString& label, std::function<bool(TubeCAD::Model::Sketch&)>)> runUndoableSketchMutation;
        std::function<void()> refreshSketchVisuals;
        std::function<void(const QString&)> setPromptText;
    };

    explicit ToolFirstWorkflowCoordinator(Hooks hooks, QObject* parent = nullptr);
    ~ToolFirstWorkflowCoordinator() override = default;

    void applyTheme(bool dark);

    // Core Tool-First entry point for part.extrude / part.cut_extrude / part.revolve
    bool invokeSolidFeatureCommand(const QString& solidCommandId);
    // Called when user triggers sketch.to_extrude / sketch.to_cut / sketch.to_revolve inside Sketch 2D
    bool finishSketchAndLaunchFeature(const QString& solidCommandId);
    // Manual ribbon command: sketch.check_gaps
    void checkAndMagnifyGaps();
    // 1-Click Close Gaps (Undo-backed)
    bool closeAllGapsUndoable();
    void refreshPassiveDots();

    // Lifecycle notifications from SketchSessionController
    void onPendingPlaneSelectionChanged(bool pending);
    void onSketchModeEntered();
    void onSketchModeExited();

    bool hasPendingSolidCommand() const noexcept { return !m_pendingSolidCommand.isEmpty(); }
    QString pendingSolidCommand() const noexcept { return m_pendingSolidCommand; }
    void cancelPendingSolidCommand();

    static TubeCAD::Model::Sketch* findUnconsumedClosedSketch(const TubeCAD::Model::PartDocument* doc);
    static QString displayNameForSolidCommand(const QString& cmdId);

signals:
    void statusMessage(const QString& message);
    void pendingCommandChanged(const QString& cmdId);

private:
    Hooks m_hooks;
    QString m_pendingSolidCommand;
    int m_armedSketchId = -1;
    bool m_reopeningForGapFix = false;
};
