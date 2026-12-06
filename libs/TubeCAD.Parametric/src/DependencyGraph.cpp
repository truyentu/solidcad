// libs/TubeCAD.Parametric/src/DependencyGraph.cpp
#include <TubeCAD/Parametric/DependencyGraph.h>
#include <TubeCAD/Parametric/IParametricObject.h>

#include <QLoggingCategory>

#include <algorithm>
#include <functional>
#include <queue>
#include <utility>

Q_LOGGING_CATEGORY(lcCadDag, "tubecad.parametric.dag", QtWarningMsg)

namespace TubeCAD::Parametric {

DependencyGraph::DependencyGraph(QObject* parent)
    : QObject(parent)
{
}

DependencyGraph::~DependencyGraph() = default;

std::uint64_t DependencyGraph::rankOf(int objectId) const
{
    const auto it = m_orderRanks.find(objectId);
    return (it != m_orderRanks.end()) ? it->second : UINT64_MAX;
}

void DependencyGraph::setObjectOrderRank(int objectId, std::uint64_t rank)
{
    if (m_objects.find(objectId) == m_objects.end()) return;
    m_orderRanks[objectId] = rank;
    if (rank >= m_nextOrderRank && rank < UINT64_MAX) {
        m_nextOrderRank = rank + 1;
    }
}

void DependencyGraph::syncTimelineOrder(const std::vector<int>& orderedObjectIds)
{
    std::uint64_t rank = 1;
    for (int id : orderedObjectIds) {
        if (m_objects.find(id) != m_objects.end()) {
            m_orderRanks[id] = rank++;
        }
    }
    // Preserve deterministic order for any remaining graph nodes not in orderedObjectIds
    if (rank <= m_objects.size()) {
        std::vector<std::pair<std::uint64_t, int>> rest;
        for (const auto& [id, obj] : m_objects) {
            (void)obj;
            if (std::find(orderedObjectIds.begin(), orderedObjectIds.end(), id) == orderedObjectIds.end()) {
                rest.emplace_back(rankOf(id), id);
            }
        }
        std::sort(rest.begin(), rest.end());
        for (const auto& [oldRank, id] : rest) {
            (void)oldRank;
            m_orderRanks[id] = rank++;
        }
    }
    m_nextOrderRank = std::max(m_nextOrderRank, rank);
}

void DependencyGraph::addObject(IParametricObject* object)
{
    if (!object) return;

    const int id = object->id();
    qCDebug(lcCadDag) << "[DependencyGraph::addObject] Adding object id=" << id << "name=" << object->name();
    m_objects[id] = object;
    if (m_orderRanks.find(id) == m_orderRanks.end()) {
        m_orderRanks[id] = m_nextOrderRank++;
    }

    updateDependencies(id);

    qCDebug(lcCadDag) << "[DependencyGraph::addObject] m_objects size now:" << m_objects.size();
    emit objectAdded(id);
}

void DependencyGraph::removeObject(int objectId)
{
    auto it = m_objects.find(objectId);
    if (it == m_objects.end()) return;

    for (auto& [id, deps] : m_dependents) {
        (void)id;
        deps.erase(objectId);
    }

    m_dependents.erase(objectId);
    m_orderRanks.erase(objectId);
    m_objects.erase(it);

    emit objectRemoved(objectId);
}

IParametricObject* DependencyGraph::object(int id) const
{
    auto it = m_objects.find(id);
    return (it != m_objects.end()) ? it->second : nullptr;
}

std::vector<IParametricObject*> DependencyGraph::allObjects() const
{
    std::vector<std::pair<std::pair<std::uint64_t, int>, IParametricObject*>> keyed;
    keyed.reserve(m_objects.size());
    for (const auto& [id, obj] : m_objects) {
        keyed.push_back({{rankOf(id), id}, obj});
    }
    std::sort(keyed.begin(), keyed.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    std::vector<IParametricObject*> result;
    result.reserve(keyed.size());
    for (const auto& entry : keyed) {
        result.push_back(entry.second);
    }
    return result;
}

void DependencyGraph::updateDependencies(int objectId)
{
    auto* obj = object(objectId);
    if (!obj) return;

    for (auto& [id, deps] : m_dependents) {
        (void)id;
        deps.erase(objectId);
    }

    for (int depId : obj->dependencies()) {
        m_dependents[depId].insert(objectId);
    }

    emit dependenciesChanged(objectId);
}

std::vector<int> DependencyGraph::dependents(int objectId) const
{
    auto it = m_dependents.find(objectId);
    if (it == m_dependents.end()) return {};

    std::vector<int> result(it->second.begin(), it->second.end());
    std::sort(result.begin(), result.end(), [this](int a, int b) {
        return std::make_pair(rankOf(a), a) < std::make_pair(rankOf(b), b);
    });
    return result;
}

std::vector<int> DependencyGraph::recomputeOrder() const
{
    qCDebug(lcCadDag) << "[DependencyGraph::recomputeOrder] m_objects.size()=" << m_objects.size();

    using OrderKey = std::pair<std::uint64_t, int>;
    std::unordered_map<int, int> inDegree;
    inDegree.reserve(m_objects.size());

    for (const auto& [id, obj] : m_objects) {
        int deg = 0;
        for (int depId : obj->dependencies()) {
            if (m_objects.find(depId) != m_objects.end()) {
                ++deg;
            }
        }
        inDegree[id] = deg;
        qCDebug(lcCadDag) << "[DependencyGraph::recomputeOrder] id=" << id << "name=" << obj->name() << "inDegree=" << deg;
    }

    std::priority_queue<OrderKey, std::vector<OrderKey>, std::greater<OrderKey>> zeroInDegree;
    for (const auto& [id, degree] : inDegree) {
        if (degree == 0) {
            zeroInDegree.emplace(rankOf(id), id);
        }
    }

    std::vector<int> result;
    result.reserve(m_objects.size());

    while (!zeroInDegree.empty()) {
        const int current = zeroInDegree.top().second;
        zeroInDegree.pop();
        result.push_back(current);

        auto it = m_dependents.find(current);
        if (it != m_dependents.end()) {
            for (int depId : it->second) {
                if (--inDegree[depId] == 0) {
                    zeroInDegree.emplace(rankOf(depId), depId);
                }
            }
        }
    }

    qCDebug(lcCadDag) << "[DependencyGraph::recomputeOrder] result size=" << result.size();
    return result;
}

std::vector<int> DependencyGraph::dirtyObjects() const
{
    std::vector<int> result;
    for (const auto& [id, obj] : m_objects) {
        if (obj->isDirty()) {
            result.push_back(id);
        }
    }
    std::sort(result.begin(), result.end(), [this](int a, int b) {
        return std::make_pair(rankOf(a), a) < std::make_pair(rankOf(b), b);
    });
    return result;
}

void DependencyGraph::markDirty(int objectId)
{
    auto* obj = object(objectId);
    if (!obj) return;

    obj->setDirty(true);

    auto it = m_dependents.find(objectId);
    if (it != m_dependents.end()) {
        for (int depId : it->second) {
            markDirty(depId);
        }
    }
}

bool DependencyGraph::hasCircularDependency() const
{
    return recomputeOrder().size() != m_objects.size();
}

void DependencyGraph::clear()
{
    m_objects.clear();
    m_dependents.clear();
    m_orderRanks.clear();
    m_nextOrderRank = 1;
}

int DependencyGraph::count() const
{
    return static_cast<int>(m_objects.size());
}

} // namespace TubeCAD::Parametric
