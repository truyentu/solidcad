// libs/TubeCAD.App/include/TubeCAD/App/Commands/CommandManager.h
#pragma once

#include "ICommand.h"
#include <QObject>
#include <QUndoStack>
#include <unordered_map>
#include <deque>
#include <memory>

namespace TubeCAD::App {

/**
 * @brief Manages command registration, execution, and undo/redo
 */
class CommandManager : public QObject {
    Q_OBJECT

public:
    explicit CommandManager(QObject* parent = nullptr);
    ~CommandManager() override;

    // === Command Registration ===
    void registerCommand(const QString& id, CommandFactory factory);
    bool executeCommand(const QString& id);
    bool canExecuteCommand(const QString& id) const;
    QStringList registeredCommands() const;

    // === Direct Command Execution ===
    bool execute(std::unique_ptr<ICommand> command);

    // === Undo/Redo ===
    bool undo();
    bool redo();
    bool canUndo() const;
    bool canRedo() const;
    QString undoText() const;
    QString redoText() const;
    void clearHistory();

    // === Stack Management ===
    void setUndoLimit(int limit);
    int undoLimit() const { return m_undoLimit; }
    int undoCount() const { return static_cast<int>(m_undoStack.size()); }
    int redoCount() const { return static_cast<int>(m_redoStack.size()); }

signals:
    void commandExecuted(const QString& name, bool success);
    void commandFailed(const QString& id, const QString& error);
    void undoAvailableChanged(bool available);
    void redoAvailableChanged(bool available);
    void undoTextChanged(const QString& text);
    void redoTextChanged(const QString& text);

private:
    void updateSignals();

    std::unordered_map<QString, CommandFactory> m_factories;
    std::deque<std::unique_ptr<ICommand>> m_undoStack;
    std::deque<std::unique_ptr<ICommand>> m_redoStack;
    int m_undoLimit = 100;
};

} // namespace TubeCAD::App
