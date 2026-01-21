// libs/TubeCAD.App/include/TubeCAD/App/Commands/ICommand.h
#pragma once

#include <QString>
#include <memory>
#include <functional>

namespace TubeCAD::App {

/**
 * @brief Base interface for undoable commands
 */
class ICommand {
public:
    virtual ~ICommand() = default;

    virtual QString name() const = 0;
    virtual QString description() const { return name(); }

    virtual bool execute() = 0;
    virtual bool undo() = 0;
    virtual bool canExecute() const = 0;
    virtual bool canUndo() const { return true; }

    virtual bool mergeWith(const ICommand* other) { Q_UNUSED(other); return false; }
};

using CommandFactory = std::function<std::unique_ptr<ICommand>()>;

} // namespace TubeCAD::App
