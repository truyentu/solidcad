// libs/TubeCAD.App/src/Commands/InteractionCoordinator.cpp
#include <TubeCAD/App/Commands/InteractionCoordinator.h>

#include <algorithm>
#include <utility>

namespace TubeCAD::App {

InteractionCoordinator::InteractionCoordinator(
    CommandRegistry& registry,
    QUndoStack* undoStack,
    QObject* parent)
    : QObject(parent)
    , m_registry(registry)
{
    if (undoStack != nullptr) {
        m_undoStack = undoStack;
    } else {
        m_ownedUndoStack = std::make_unique<QUndoStack>();
        m_undoStack = m_ownedUndoStack.get();
    }

    const QPointer<InteractionCoordinator> self(this);
    m_toolContext.setPromptText = [self](const QString& text) {
        if (!self) return;
        self->setPromptTextInternal(text);
    };
    m_toolContext.setSelectionMask = [self](uint32_t mask) {
        if (!self) return;
        self->setSelectionMaskInternal(mask);
    };
    m_toolContext.setValidationSummary = [self](const ValidationSummary& summary) {
        if (!self) return;
        self->m_lastValidation = summary;
        emit self->validationChanged(self->m_lastValidation);
        if (self && self->m_activeTool &&
            (self->m_state == InteractionState::ToolPicking ||
             self->m_state == InteractionState::PreviewReady)) {
            self->updateActiveToolReadinessState();
        }
    };
    m_toolContext.setActivePickSlot = [self](int slotIndex) {
        if (!self) return;
        self->setActivePickSlotInternal(slotIndex, /*syncSelectionMask=*/true);
    };
    m_toolContext.requestViewportRefresh = [self]() {
        if (!self) return;
        emit self->viewportRefreshRequested();
    };
}

InteractionCoordinator::~InteractionCoordinator() {
    auto tool = std::move(m_activeTool);
    m_activeDescriptor.reset();
    m_activeSchema.fields.clear();
    m_pickSlotCounts.clear();
    m_activePickSlotIndex = -1;
    m_selectionMask = 0U;
    m_promptText.clear();
    m_lastValidation = ValidationSummary::ok();
    if (tool) {
        tool->onCancel();
    }
}

QString InteractionCoordinator::activeCommandId() const {
    return m_activeDescriptor.has_value() ? m_activeDescriptor->id : QString();
}

std::optional<CommandDescriptor> InteractionCoordinator::activeDescriptor() const {
    return m_activeDescriptor;
}

bool InteractionCoordinator::canUndo() const {
    return m_undoStack && m_undoStack->canUndo();
}

bool InteractionCoordinator::canRedo() const {
    return m_undoStack && m_undoStack->canRedo();
}

bool InteractionCoordinator::activateTool(const QString& commandId) {
    const auto desc = m_registry.descriptor(commandId);
    if (!desc.has_value() || (desc->requiresSketchMode && !m_inSketchMode)) {
        return false;
    }

    auto tool = m_registry.createTool(commandId);
    if (!tool) return false;

    const QPointer<InteractionCoordinator> self(this);
    if (m_activeTool) {
        cancelActiveToolInternal(/*emitToolCleared=*/false);
        if (!self || m_activeTool) return false;
        if (desc->requiresSketchMode && !m_inSketchMode) {
            emit activeToolChanged(QString());
            if (self && !m_activeTool) {
                setState(restState());
            }
            return false;
        }
    }

    IInteractiveTool* const newToolPtr = tool.get();
    m_activeTool = std::move(tool);
    m_activeDescriptor = *desc;
    m_activeSchema = newToolPtr->propertySchema();
    m_lastValidation = ValidationSummary::ok();

    emit activeToolChanged(m_activeDescriptor->id);
    if (!self || m_activeTool.get() != newToolPtr) return false;

    resetPickSlotsFromSchema();
    if (!self || m_activeTool.get() != newToolPtr) return false;

    newToolPtr->onActivate(m_toolContext);
    if (!self || m_activeTool.get() != newToolPtr) return false;

    updateActiveToolReadinessState();
    return self && m_activeTool.get() == newToolPtr;
}

void InteractionCoordinator::handleEntityPicked(const PickHit& hit) {
    if (!m_activeTool) return;

    const QPointer<InteractionCoordinator> self(this);
    IInteractiveTool* const expectedTool = m_activeTool.get();
    const int slotBefore = m_activePickSlotIndex;
    expectedTool->onEntityPicked(hit);
    if (!self || m_activeTool.get() != expectedTool) return;

    const int totalSlots = static_cast<int>(m_pickSlotCounts.size());
    if (m_activePickSlotIndex == slotBefore && slotBefore >= 0 && slotBefore < totalSlots) {
        const auto idx = static_cast<std::size_t>(slotBefore);
        ++m_pickSlotCounts[idx];

        const PickSlotField* slot = m_activeSchema.findPickSlot(slotBefore);
        const int required = slot ? std::max(1, slot->minCount) : 1;
        if (slot && slot->autoAdvance && m_pickSlotCounts[idx] >= required) {
            for (int offset = 1; offset < totalSlots; ++offset) {
                const int candidateIdx = (slotBefore + offset) % totalSlots;
                const PickSlotField* candidate = m_activeSchema.findPickSlot(candidateIdx);
                const int target = candidate ? std::max(1, candidate->minCount) : 1;
                if (m_pickSlotCounts[static_cast<std::size_t>(candidateIdx)] < target) {
                    setActivePickSlotInternal(candidateIdx, /*syncSelectionMask=*/true);
                    if (!self || m_activeTool.get() != expectedTool) return;
                    break;
                }
            }
        }
    }

    updateActiveToolReadinessState();
}

void InteractionCoordinator::handlePropertyChanged(
    const QString& key,
    const PropertyValue& value)
{
    if (!m_activeTool) return;

    const QPointer<InteractionCoordinator> self(this);
    IInteractiveTool* const expectedTool = m_activeTool.get();
    expectedTool->onPropertyChanged(key, value);
    if (!self || m_activeTool.get() != expectedTool) return;

    if (const auto* picks = std::get_if<std::vector<PickHit>>(&value)) {
        const int slotIndex = m_activeSchema.pickSlotIndexForKey(key);
        if (slotIndex >= 0 && slotIndex < static_cast<int>(m_pickSlotCounts.size())) {
            m_pickSlotCounts[static_cast<std::size_t>(slotIndex)] =
                static_cast<int>(picks->size());
        }
    }

    m_lastValidation = expectedTool->validate();
    emit validationChanged(m_lastValidation);
    if (!self || m_activeTool.get() != expectedTool) return;

    updateActiveToolReadinessState();
}

void InteractionCoordinator::refreshActiveToolState() {
    if (!m_activeTool) return;
    const QPointer<InteractionCoordinator> self(this);
    IInteractiveTool* const expectedTool = m_activeTool.get();
    m_lastValidation = expectedTool->validate();
    emit validationChanged(m_lastValidation);
    if (!self || m_activeTool.get() != expectedTool) return;
    updateActiveToolReadinessState();
}

bool InteractionCoordinator::requestCommit() {
    if (!m_activeTool ||
        m_state != InteractionState::PreviewReady ||
        !m_activeTool->isReadyToPreview()) {
        return false;
    }

    const QPointer<InteractionCoordinator> self(this);
    IInteractiveTool* const committedTool = m_activeTool.get();

    setState(InteractionState::Validating);
    if (!self || m_activeTool.get() != committedTool) return false;

    m_lastValidation = committedTool->validate();
    emit validationChanged(m_lastValidation);
    if (!self || m_activeTool.get() != committedTool) return false;

    if (!m_lastValidation.valid || m_lastValidation.hasErrors()) {
        updateActiveToolReadinessState();
        return false;
    }

    setState(InteractionState::Committing);
    if (!self || m_activeTool.get() != committedTool) return false;

    std::unique_ptr<QUndoCommand> command = committedTool->commit();
    if (!self) return false;
    if (!command) {
        if (m_activeTool.get() == committedTool) {
            updateActiveToolReadinessState();
        }
        return false;
    }
    if (m_undoStack) {
        m_undoStack->push(command.release());
    } else {
        command->redo();
    }
    if (!self || m_activeTool.get() != committedTool) return true;

    if (committedTool->continuousRepeat()) {
        m_activeSchema = committedTool->propertySchema();
        m_lastValidation = ValidationSummary::ok();
        resetPickSlotsFromSchema();
        if (!self || m_activeTool.get() != committedTool) return true;
        committedTool->onActivate(m_toolContext);
        if (!self || m_activeTool.get() != committedTool) return true;
        updateActiveToolReadinessState();
    } else {
        clearActiveToolState(/*emitToolCleared=*/true);
        if (self && !m_activeTool) {
            setState(restState());
        }
    }
    return true;
}

void InteractionCoordinator::handleEscape() {
    if (m_activeTool) {
        const QPointer<InteractionCoordinator> self(this);
        cancelActiveToolInternal(/*emitToolCleared=*/true);
        if (self && !m_activeTool) {
            setState(restState());
        }
        return;
    }
    if (m_state == InteractionState::Idle3D) {
        emit selectionCleared();
    }
}

void InteractionCoordinator::setActivePickSlot(int slotIndex) {
    if (!m_activeTool) return;
    setActivePickSlotInternal(slotIndex, /*syncSelectionMask=*/true);
}

void InteractionCoordinator::enterSketchMode() {
    const QPointer<InteractionCoordinator> self(this);
    if (m_activeTool) cancelActiveToolInternal(/*emitToolCleared=*/true);
    if (!self) return;
    if (m_workspaceMode != WorkspaceMode::Design) {
        m_workspaceMode = WorkspaceMode::Design;
        emit workspaceModeChanged(m_workspaceMode);
        if (!self) return;
    }
    m_inSketchMode = true;
    if (!m_activeTool) {
        setState(InteractionState::SketchEdit2D);
    }
}

void InteractionCoordinator::exitSketchMode() {
    const QPointer<InteractionCoordinator> self(this);
    if (m_activeTool) cancelActiveToolInternal(/*emitToolCleared=*/true);
    if (!self) return;
    m_inSketchMode = false;
    if (!m_activeTool) {
        setState(restState());
    }
}

void InteractionCoordinator::setWorkspaceMode(WorkspaceMode mode) {
    const QPointer<InteractionCoordinator> self(this);
    if (m_activeTool) cancelActiveToolInternal(/*emitToolCleared=*/true);
    if (!self) return;
    if (mode == WorkspaceMode::FabricateCAM) {
        m_inSketchMode = false;
    }
    if (m_workspaceMode != mode) {
        m_workspaceMode = mode;
        emit workspaceModeChanged(m_workspaceMode);
        if (!self) return;
    }
    if (!m_activeTool) {
        setState(restState());
    }
}

bool InteractionCoordinator::undo() {
    const QPointer<InteractionCoordinator> self(this);
    if (m_activeTool) {
        cancelActiveToolInternal(/*emitToolCleared=*/true);
        if (!self) return false;
        if (!m_activeTool) {
            setState(restState());
            if (!self) return false;
        }
    }
    if (!m_undoStack || !m_undoStack->canUndo()) return false;
    m_undoStack->undo();
    return true;
}

bool InteractionCoordinator::redo() {
    const QPointer<InteractionCoordinator> self(this);
    if (m_activeTool) {
        cancelActiveToolInternal(/*emitToolCleared=*/true);
        if (!self) return false;
        if (!m_activeTool) {
            setState(restState());
            if (!self) return false;
        }
    }
    if (!m_undoStack || !m_undoStack->canRedo()) return false;
    m_undoStack->redo();
    return true;
}

InteractionState InteractionCoordinator::restState() const {
    if (m_workspaceMode == WorkspaceMode::FabricateCAM) {
        return InteractionState::FabricateCAM;
    }
    return m_inSketchMode ? InteractionState::SketchEdit2D : InteractionState::Idle3D;
}

void InteractionCoordinator::setState(InteractionState newState) {
    if (m_state == newState) return;
    m_state = newState;
    emit stateChanged(m_state);
}

void InteractionCoordinator::setPromptTextInternal(const QString& text) {
    if (m_promptText == text) return;
    m_promptText = text;
    emit promptChanged(m_promptText);
}

void InteractionCoordinator::setSelectionMaskInternal(uint32_t mask) {
    if (m_selectionMask == mask) return;
    m_selectionMask = mask;
    emit selectionMaskChanged(m_selectionMask);
}

void InteractionCoordinator::setActivePickSlotInternal(
    int slotIndex,
    bool syncSelectionMask)
{
    const int totalSlots = static_cast<int>(m_pickSlotCounts.size());
    if (slotIndex < -1 || slotIndex >= totalSlots) return;
    const QPointer<InteractionCoordinator> self(this);
    IInteractiveTool* const toolBefore = m_activeTool.get();
    if (m_activePickSlotIndex != slotIndex) {
        m_activePickSlotIndex = slotIndex;
        emit activePickSlotChanged(m_activePickSlotIndex);
        if (!self || m_activeTool.get() != toolBefore || m_activePickSlotIndex != slotIndex) {
            return;
        }
    }
    if (syncSelectionMask) {
        if (slotIndex < 0) {
            setSelectionMaskInternal(0U);
        } else if (const PickSlotField* slot = m_activeSchema.findPickSlot(slotIndex)) {
            setSelectionMaskInternal(slot->selectionMask);
        }
    }
}

void InteractionCoordinator::resetPickSlotsFromSchema() {
    const int totalSlots = m_activeSchema.pickSlotCount();
    m_pickSlotCounts.assign(static_cast<std::size_t>(totalSlots), 0);
    setActivePickSlotInternal(totalSlots > 0 ? 0 : -1, /*syncSelectionMask=*/true);
}

void InteractionCoordinator::clearActiveToolState(bool emitToolCleared) {
    const QPointer<InteractionCoordinator> self(this);
    m_activeTool.reset();
    m_activeDescriptor.reset();
    m_activeSchema.fields.clear();
    m_pickSlotCounts.clear();
    m_lastValidation = ValidationSummary::ok();
    setActivePickSlotInternal(-1, /*syncSelectionMask=*/true);
    if (!self || m_activeTool) return;
    setPromptTextInternal(QString());
    if (self && emitToolCleared && !m_activeTool) {
        emit activeToolChanged(QString());
    }
}

void InteractionCoordinator::cancelActiveToolInternal(bool emitToolCleared) {
    const QPointer<InteractionCoordinator> self(this);
    auto tool = std::move(m_activeTool);
    m_activeDescriptor.reset();
    m_activeSchema.fields.clear();
    m_pickSlotCounts.clear();
    m_lastValidation = ValidationSummary::ok();
    if (tool) {
        tool->onCancel();
    }
    if (!self || m_activeTool) return;
    setActivePickSlotInternal(-1, /*syncSelectionMask=*/true);
    if (!self || m_activeTool) return;
    setPromptTextInternal(QString());
    if (self && emitToolCleared && !m_activeTool) {
        emit activeToolChanged(QString());
    }
}

void InteractionCoordinator::updateActiveToolReadinessState() {
    if (!m_activeTool) {
        setState(restState());
        return;
    }
    setState(m_activeTool->isReadyToPreview()
        ? InteractionState::PreviewReady
        : InteractionState::ToolPicking);
}

} // namespace TubeCAD::App
