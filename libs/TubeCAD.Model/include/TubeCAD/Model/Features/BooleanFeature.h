// libs/TubeCAD.Model/include/TubeCAD/Model/Features/BooleanFeature.h
#pragma once

#include "IFeature.h"
#include <QString>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::Model {

/**
 * @brief Boolean operation types
 */
enum class BooleanType {
    Union,      ///< Fuse two shapes together
    Cut,        ///< Subtract second from first
    Intersection ///< Common volume only
};

/**
 * @brief Feature that performs boolean operations on two shapes
 *
 * Uses BRepAlgoAPI_Fuse, BRepAlgoAPI_Cut, BRepAlgoAPI_Common
 */
class BooleanFeature : public IFeature {
public:
    BooleanFeature(int id);
    ~BooleanFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return "BooleanFeature"; }
    std::vector<int> dependencies() const override;
    bool recompute() override;
    bool isDirty() const override { return m_isDirty; }
    void setDirty(bool dirty) override { m_isDirty = dirty; }
    bool isValid() const override;
    QString errorMessage() const override { return m_errorMessage; }

    // === IFeature ===
    const TopoDS_Shape& shape() const override { return m_shape; }
    bool hasShape() const override { return !m_shape.IsNull(); }
    bool isSuppressed() const override { return m_isSuppressed; }
    void setSuppressed(bool suppressed) override { m_isSuppressed = suppressed; }

    // === Boolean Parameters ===

    /**
     * @brief Set the first (base) shape
     */
    void setFirstShape(IFeature* feature);
    IFeature* firstShape() const { return m_firstShape; }

    /**
     * @brief Set the second (tool) shape
     */
    void setSecondShape(IFeature* feature);
    IFeature* secondShape() const { return m_secondShape; }

    /**
     * @brief Set the boolean operation type
     */
    void setBooleanType(BooleanType type);
    BooleanType booleanType() const { return m_booleanType; }

private:
    int m_id;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    IFeature* m_firstShape = nullptr;
    IFeature* m_secondShape = nullptr;
    BooleanType m_booleanType = BooleanType::Union;

    TopoDS_Shape m_shape;
};

} // namespace TubeCAD::Model
