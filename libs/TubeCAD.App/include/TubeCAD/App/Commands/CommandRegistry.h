// libs/TubeCAD.App/include/TubeCAD/App/Commands/CommandRegistry.h
#pragma once

#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/IInteractiveTool.h>

#include <QHash>
#include <QString>

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

namespace TubeCAD::App {

class CommandRegistry {
public:
    CommandRegistry() = default;
    ~CommandRegistry() = default;

    bool registerTool(ToolFactory factory);
    bool registerTool(const CommandDescriptor& descriptor, ToolFactory factory);

    bool hasCommand(const QString& id) const;
    std::optional<CommandDescriptor> descriptor(const QString& id) const;
    std::unique_ptr<IInteractiveTool> createTool(const QString& id) const;

    std::vector<CommandDescriptor> commandsForTab(WorkflowTab tab) const;
    std::vector<CommandDescriptor> allDescriptors() const;

    std::size_t commandCount() const { return m_entries.size(); }
    void clear();

private:
    struct Entry {
        CommandDescriptor descriptor;
        ToolFactory factory;
    };

    std::vector<Entry> m_entries;
    QHash<QString, std::size_t> m_indexById;
};

} // namespace TubeCAD::App
