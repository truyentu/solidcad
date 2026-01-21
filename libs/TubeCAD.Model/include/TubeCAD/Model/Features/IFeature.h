// libs/TubeCAD.Model/include/TubeCAD/Model/Features/IFeature.h
#pragma once

#include <TubeCAD/Parametric/IParametricObject.h>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::Model {

/**
 * @brief Base interface for all features
 *
 * Features are parametric objects that produce geometry.
 */
class IFeature : public Parametric::IParametricObject {
public:
    virtual ~IFeature() = default;

    /**
     * @brief Get the output shape
     */
    virtual const TopoDS_Shape& shape() const = 0;

    /**
     * @brief Check if feature has valid output geometry
     */
    virtual bool hasShape() const = 0;

    /**
     * @brief Feature is suppressed (excluded from model)
     */
    virtual bool isSuppressed() const = 0;
    virtual void setSuppressed(bool suppressed) = 0;
};

} // namespace TubeCAD::Model
