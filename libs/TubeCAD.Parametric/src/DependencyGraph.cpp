// libs/TubeCAD.Parametric/src/DependencyGraph.cpp
#include <TubeCAD/Parametric/DependencyGraph.h>
#include <TubeCAD/Parametric/IParametricObject.h>
#include <queue>
#include <algorithm>

namespace TubeCAD::Parametric {

DependencyGraph::DependencyGraph(QObject* parent)
    : QObject(parent)
{
}

DependencyGraph::~DependencyGraph() = default;

void DependencyGraph::addObject(IParametricObject* object) {
    if (!object) return;

    int id = object->id();
    m_objects[id] = object;

    // Build dependency relationships
    updateDependencies(id);

    emit objectAdded(id);
}

void DependencyGraph::removeObject(int objectId) {
    auto it = m_objects.find(objectId);
    if (it == m_objects.end()) return;

    // Remove from dependents of other objects
    for (auto& [id, deps] : m_dependents) {
        deps.erase(objectId);
    }

    // Remove own dependents tracking
    m_dependents.erase(objectId);

    m_objects.erase(it);

    emit objectRemoved(objectId);
}

IParametricObject* DependencyGraph::object(int id) const {
    auto it = m_objects.find(id);
    return (it != m_objects.end()) ? it->second : nullptr;
}

std::vector<IParametricObject*> DependencyGraph::allObjects() const {
    std::vector<IParametricObject*> result;
    result.reserve(m_objects.size());
    for (const auto& [id, obj] : m_objects) {
        result.push_back(obj);
    }
    return result;
}

void DependencyGraph::updateDependencies(int objectId) {
    auto* obj = object(objectId);
    if (!obj) return;

    // Clear old reverse dependencies
    for (auto& [id, deps] : m_dependents) {
        deps.erase(objectId);
    }

    // Add new reverse dependencies
    for (int depId : obj->dependencies()) {
        m_dependents[depId].insert(objectId);
    }

    emit dependenciesChanged(objectId);
}

std::vector<int> DependencyGraph::dependents(int objectId) const {
    auto it = m_dependents.find(objectId);
    if (it == m_dependents.end()) return {};

    return std::vector<int>(it->second.begin(), it->second.end());
}

std::vector<int> DependencyGraph::recomputeOrder() const {
    // Kahn's algorithm for topological sort
    std::unordered_map<int, int> inDegree;

    // Initialize in-degree for all objects
    for (const auto& [id, obj] : m_objects) {
        if (inDegree.find(id) == inDegree.end()) {
            inDegree[id] = 0;
        }
        for (int depId : obj->dependencies()) {
            // Only count dependencies that exist in graph
            if (m_objects.find(depId) != m_objects.end()) {
                inDegree[id]++;
            }
        }
    }

    // Start with objects that have no dependencies
    std::queue<int> zeroInDegree;
    for (const auto& [id, degree] : inDegree) {
        if (degree == 0) {
            zeroInDegree.push(id);
        }
    }

    std::vector<int> result;
    result.reserve(m_objects.size());

    while (!zeroInDegree.empty()) {
        int current = zeroInDegree.front();
        zeroInDegree.pop();
        result.push_back(current);

        // Reduce in-degree of dependents
        auto it = m_dependents.find(current);
        if (it != m_dependents.end()) {
            for (int depId : it->second) {
                if (--inDegree[depId] == 0) {
                    zeroInDegree.push(depId);
                }
            }
        }
    }

    return result;
}

std::vector<int> DependencyGraph::dirtyObjects() const {
    std::vector<int> result;

    for (const auto& [id, obj] : m_objects) {
        if (obj->isDirty()) {
            result.push_back(id);
        }
    }

    return result;
}

void DependencyGraph::markDirty(int objectId) {
    auto* obj = object(objectId);
    if (!obj) return;

    obj->setDirty(true);

    // Recursively mark dependents as dirty
    auto it = m_dependents.find(objectId);
    if (it != m_dependents.end()) {
        for (int depId : it->second) {
            markDirty(depId);
        }
    }
}

bool DependencyGraph::hasCircularDependency() const {
    // If topological sort doesn't include all objects, there's a cycle
    return recomputeOrder().size() != m_objects.size();
}

void DependencyGraph::clear() {
    m_objects.clear();
    m_dependents.clear();
}

int DependencyGraph::count() const {
    return static_cast<int>(m_objects.size());
}

} // namespace TubeCAD::Parametric
