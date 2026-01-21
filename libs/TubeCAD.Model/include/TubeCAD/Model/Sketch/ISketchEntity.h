// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/ISketchEntity.h
#pragma once

#include <QString>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <vector>

namespace TubeCAD::Model {

class Sketch;

/**
 * @brief Entity type enumeration
 */
enum class SketchEntityType {
    Point,
    Line,
    Circle,
    Arc,
    Spline,
    Rectangle
};

/**
 * @brief Base interface for all sketch entities
 */
class ISketchEntity {
public:
    virtual ~ISketchEntity() = default;

    /**
     * @brief Unique ID within the sketch
     */
    virtual int id() const = 0;

    /**
     * @brief Entity type
     */
    virtual SketchEntityType type() const = 0;

    /**
     * @brief Type name for serialization
     */
    virtual QString typeName() const = 0;

    /**
     * @brief Parent sketch
     */
    virtual Sketch* sketch() const = 0;

    /**
     * @brief Is entity construction geometry (not exported)
     */
    virtual bool isConstruction() const = 0;
    virtual void setConstruction(bool construction) = 0;

    /**
     * @brief Is entity fully constrained
     */
    virtual bool isFullyConstrained() const = 0;

    /**
     * @brief Get constraint IDs on this entity
     */
    virtual std::vector<int> constraints() const = 0;

    /**
     * @brief Add constraint ID to this entity
     */
    virtual void addConstraint(int constraintId) = 0;

    /**
     * @brief Remove constraint ID from this entity
     */
    virtual void removeConstraint(int constraintId) = 0;

    /**
     * @brief Get bounding box
     */
    virtual void boundingBox(Geometry::Point3& min, Geometry::Point3& max) const = 0;
};

} // namespace TubeCAD::Model
