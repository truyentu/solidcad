// libs/TubeCAD.App/src/Commands/CommandManager.cpp
#include <TubeCAD/App/Commands/CommandManager.h>

namespace TubeCAD::App {

CommandManager::CommandManager(QObject* parent)
    : QObject(parent)
{
}

CommandManager::~CommandManager() = default;

void CommandManager::registerCommand(const QString& id, CommandFactory factory) {
    m_factories[id] = std::move(factory);
}

bool CommandManager::executeCommand(const QString& id) {
    auto it = m_factories.find(id);
    if (it == m_factories.end()) {
        emit commandFailed(id, tr("Unknown command: %1").arg(id));
        return false;
    }

    auto command = it->second();
    if (!command) {
        emit commandFailed(id, tr("Failed to create command: %1").arg(id));
        return false;
    }

    return execute(std::move(command));
}

bool CommandManager::canExecuteCommand(const QString& id) const {
    auto it = m_factories.find(id);
    if (it == m_factories.end()) {
        return false;
    }

    auto command = it->second();
    return command && command->canExecute();
}

QStringList CommandManager::registeredCommands() const {
    QStringList result;
    for (const auto& [id, factory] : m_factories) {
        result.append(id);
    }
    return result;
}

bool CommandManager::execute(std::unique_ptr<ICommand> command) {
    if (!command || !command->canExecute()) {
        return false;
    }

    QString name = command->name();
    bool success = command->execute();

    if (success) {
        // Clear redo stack
        m_redoStack.clear();

        // Add to undo stack
        m_undoStack.push_back(std::move(command));

        // Enforce limit
        while (static_cast<int>(m_undoStack.size()) > m_undoLimit) {
            m_undoStack.pop_front();
        }

        updateSignals();
    }

    emit commandExecuted(name, success);
    return success;
}

bool CommandManager::undo() {
    if (!canUndo()) {
        return false;
    }

    auto command = std::move(m_undoStack.back());
    m_undoStack.pop_back();

    bool success = command->undo();

    if (success) {
        m_redoStack.push_back(std::move(command));
        updateSignals();
    } else {
        // Undo failed, put command back
        m_undoStack.push_back(std::move(command));
    }

    return success;
}

bool CommandManager::redo() {
    if (!canRedo()) {
        return false;
    }

    auto command = std::move(m_redoStack.back());
    m_redoStack.pop_back();

    bool success = command->execute();

    if (success) {
        m_undoStack.push_back(std::move(command));
        updateSignals();
    } else {
        // Redo failed, put command back
        m_redoStack.push_back(std::move(command));
    }

    return success;
}

bool CommandManager::canUndo() const {
    return !m_undoStack.empty() && m_undoStack.back()->canUndo();
}

bool CommandManager::canRedo() const {
    return !m_redoStack.empty();
}

QString CommandManager::undoText() const {
    if (m_undoStack.empty()) {
        return QString();
    }
    return m_undoStack.back()->name();
}

QString CommandManager::redoText() const {
    if (m_redoStack.empty()) {
        return QString();
    }
    return m_redoStack.back()->name();
}

void CommandManager::clearHistory() {
    m_undoStack.clear();
    m_redoStack.clear();
    updateSignals();
}

void CommandManager::setUndoLimit(int limit) {
    m_undoLimit = limit;
    while (static_cast<int>(m_undoStack.size()) > m_undoLimit) {
        m_undoStack.pop_front();
    }
}

void CommandManager::updateSignals() {
    emit undoAvailableChanged(canUndo());
    emit redoAvailableChanged(canRedo());
    emit undoTextChanged(undoText());
    emit redoTextChanged(redoText());
}

} // namespace TubeCAD::App
