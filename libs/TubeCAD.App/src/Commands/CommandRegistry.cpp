// libs/TubeCAD.App/src/Commands/CommandRegistry.cpp
#include <TubeCAD/App/Commands/CommandRegistry.h>

#include <utility>

namespace TubeCAD::App {

bool CommandRegistry::registerTool(ToolFactory factory) {
    if (!factory) {
        return false;
    }
    auto probe = factory();
    if (!probe) {
        return false;
    }
    const CommandDescriptor desc = probe->descriptor();
    return registerTool(desc, std::move(factory));
}

bool CommandRegistry::registerTool(const CommandDescriptor& desc, ToolFactory factory) {
    if (!factory || desc.id.trimmed().isEmpty()) {
        return false;
    }
    if (m_indexById.contains(desc.id)) {
        return false;
    }

    const std::size_t index = m_entries.size();
    m_entries.push_back(Entry{desc, std::move(factory)});
    m_indexById.insert(desc.id, index);
    return true;
}

bool CommandRegistry::hasCommand(const QString& id) const {
    return m_indexById.contains(id);
}

std::optional<CommandDescriptor> CommandRegistry::descriptor(const QString& id) const {
    const auto it = m_indexById.constFind(id);
    if (it == m_indexById.constEnd()) {
        return std::nullopt;
    }
    return m_entries[it.value()].descriptor;
}

std::unique_ptr<IInteractiveTool> CommandRegistry::createTool(const QString& id) const {
    const auto it = m_indexById.constFind(id);
    if (it == m_indexById.constEnd()) {
        return nullptr;
    }
    const auto& factory = m_entries[it.value()].factory;
    return factory ? factory() : nullptr;
}

std::vector<CommandDescriptor> CommandRegistry::commandsForTab(WorkflowTab tab) const {
    std::vector<CommandDescriptor> result;
    result.reserve(m_entries.size());
    for (const auto& entry : m_entries) {
        if (entry.descriptor.tab == tab) {
            result.push_back(entry.descriptor);
        }
    }
    return result;
}

std::vector<CommandDescriptor> CommandRegistry::allDescriptors() const {
    std::vector<CommandDescriptor> result;
    result.reserve(m_entries.size());
    for (const auto& entry : m_entries) {
        result.push_back(entry.descriptor);
    }
    return result;
}

void CommandRegistry::clear() {
    m_entries.clear();
    m_indexById.clear();
}

} // namespace TubeCAD::App
