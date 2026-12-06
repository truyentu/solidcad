// libs/TubeCAD.App/include/TubeCAD/App/Commands/InteractionCoordinator.h
#pragma once

#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/App/Commands/PropertySchema.h>

#include <QMetaType>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUndoStack>

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace TubeCAD::App {

enum class InteractionState {
    Idle3D,
    ToolPicking,
    PreviewReady,
    Validating,
    Committing,
    SketchEdit2D,
    FabricateCAM
};

class InteractionCoordinator : public QObject {
    Q_OBJECT

public:
    explicit InteractionCoordinator(
        CommandRegistry& registry,
        QUndoStack* undoStack = nullptr,
        QObject* parent = nullptr);
    ~InteractionCoordinator() override;

    InteractionState state() const { return m_state; }
    WorkspaceMode workspaceMode() const { return m_workspaceMode; }
    bool isInSketchMode() const { return m_inSketchMode; }

    IInteractiveTool* activeTool() const { return m_activeTool.get(); }
    QString activeCommandId() const;
    std::optional<CommandDescriptor> activeDescriptor() const;
    int activePickSlotIndex() const { return m_activePickSlotIndex; }
    uint32_t currentSelectionMask() const { return m_selectionMask; }
    QString currentPromptText() const { return m_promptText; }
    const ValidationSummary& lastValidation() const { return m_lastValidation; }
    const std::vector<int>& pickSlotCounts() const { return m_pickSlotCounts; }

    QUndoStack* undoStack() const { return m_undoStack.data(); }
    bool canUndo() const;
    bool canRedo() const;

    bool activateTool(const QString& commandId);
    void handleEntityPicked(const PickHit& hit);
    void handlePropertyChanged(const QString& key, const PropertyValue& value);
    void refreshActiveToolState();
    bool requestCommit();
    void handleEscape();
    void setActivePickSlot(int slotIndex);

    void enterSketchMode();
    void exitSketchMode();
    void setWorkspaceMode(WorkspaceMode mode);

    bool undo();
    bool redo();

signals:
    void stateChanged(TubeCAD::App::InteractionState newState);
    void activeToolChanged(const QString& commandId);
    void promptChanged(const QString& promptText);
    void selectionMaskChanged(uint32_t selectionMask);
    void validationChanged(const TubeCAD::App::ValidationSummary& summary);
    void activePickSlotChanged(int slotIndex);
    void selectionCleared();
    void workspaceModeChanged(TubeCAD::App::WorkspaceMode mode);
    void viewportRefreshRequested();

private:
    InteractionState restState() const;
    void setState(InteractionState newState);
    void setPromptTextInternal(const QString& text);
    void setSelectionMaskInternal(uint32_t mask);
    void setActivePickSlotInternal(int slotIndex, bool syncSelectionMask);
    void resetPickSlotsFromSchema();
    void clearActiveToolState(bool emitToolCleared);
    void cancelActiveToolInternal(bool emitToolCleared);
    void updateActiveToolReadinessState();

    CommandRegistry& m_registry;
    std::unique_ptr<QUndoStack> m_ownedUndoStack;
    QPointer<QUndoStack> m_undoStack;

    InteractionState m_state = InteractionState::Idle3D;
    WorkspaceMode m_workspaceMode = WorkspaceMode::Design;
    bool m_inSketchMode = false;

    std::unique_ptr<IInteractiveTool> m_activeTool;
    std::optional<CommandDescriptor> m_activeDescriptor;
    PropertySchema m_activeSchema;
    std::vector<int> m_pickSlotCounts;

    int m_activePickSlotIndex = -1;
    uint32_t m_selectionMask = 0;
    QString m_promptText;
    ValidationSummary m_lastValidation;
    ToolContext m_toolContext;
};

} // namespace TubeCAD::App

Q_DECLARE_METATYPE(TubeCAD::App::InteractionState)
