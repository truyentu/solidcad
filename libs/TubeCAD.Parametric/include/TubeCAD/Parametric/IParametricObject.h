// libs/TubeCAD.Parametric/include/TubeCAD/Parametric/IParametricObject.h
#pragma once

#include <QString>
#include <vector>

namespace TubeCAD::Parametric {

class DependencyGraph;

/**
 * @brief Base interface for all parametric objects
 *
 * Objects that participate in the parametric dependency graph
 * must implement this interface.
 */
class IParametricObject {
public:
    virtual ~IParametricObject() = default;

    /**
     * @brief Unique identifier within the document
     */
    virtual int id() const = 0;

    /**
     * @brief User-visible name
     */
    virtual QString name() const = 0;
    virtual void setName(const QString& name) = 0;

    /**
     * @brief Type name for serialization
     */
    virtual QString typeName() const = 0;

    /**
     * @brief List of objects this object depends on
     */
    virtual std::vector<int> dependencies() const = 0;

    /**
     * @brief Recompute this object's state
     * Called by RecomputeEngine when dependencies change.
     * @return true if recompute succeeded
     */
    virtual bool recompute() = 0;

    /**
     * @brief Check if object needs recompute
     */
    virtual bool isDirty() const = 0;
    virtual void setDirty(bool dirty) = 0;

    /**
     * @brief Check if object is in valid state
     */
    virtual bool isValid() const = 0;

    /**
     * @brief Error message if invalid
     */
    virtual QString errorMessage() const = 0;
};

} // namespace TubeCAD::Parametric
