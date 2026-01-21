// libs/TubeCAD.Parametric/include/TubeCAD/Parametric/DependencyGraph.h
#pragma once

#include <QObject>
#include <memory>
#include <vector>
#include <unordered_map>
#include <unordered_set>

namespace TubeCAD::Parametric {

class IParametricObject;

/**
 * @brief Manages dependency relationships between parametric objects
 *
 * Maintains a DAG (Directed Acyclic Graph) of object dependencies.
 * Provides topological sort for recompute order.
 */
class DependencyGraph : public QObject {
    Q_OBJECT

public:
    explicit DependencyGraph(QObject* parent = nullptr);
    ~DependencyGraph();

    /**
     * @brief Add object to graph
     */
    void addObject(IParametricObject* object);

    /**
     * @brief Remove object from graph
     */
    void removeObject(int objectId);

    /**
     * @brief Get object by ID
     */
    IParametricObject* object(int id) const;

    /**
     * @brief Get all objects
     */
    std::vector<IParametricObject*> allObjects() const;

    /**
     * @brief Update dependencies for object
     */
    void updateDependencies(int objectId);

    /**
     * @brief Get objects that depend on given object
     */
    std::vector<int> dependents(int objectId) const;

    /**
     * @brief Get topologically sorted order for recompute
     * Objects with no dependencies come first.
     */
    std::vector<int> recomputeOrder() const;

    /**
     * @brief Get objects that need recompute (dirty and their dependents)
     */
    std::vector<int> dirtyObjects() const;

    /**
     * @brief Mark object and all dependents as dirty
     */
    void markDirty(int objectId);

    /**
     * @brief Check for circular dependencies
     */
    bool hasCircularDependency() const;

    /**
     * @brief Clear all objects
     */
    void clear();

    /**
     * @brief Get number of objects
     */
    int count() const;

signals:
    void objectAdded(int objectId);
    void objectRemoved(int objectId);
    void dependenciesChanged(int objectId);

private:
    std::unordered_map<int, IParametricObject*> m_objects;
    std::unordered_map<int, std::unordered_set<int>> m_dependents; // who depends on key
};

} // namespace TubeCAD::Parametric
