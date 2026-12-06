// libs/TubeCAD.Model/include/TubeCAD/Model/Features/BooleanFeature.h
#pragma once

#include "IFeature.h"
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

/**
 * @brief Boolean operation types
 */
enum class BooleanType {
    Union,      ///< Fuse two or more shapes together
    Cut,        ///< Subtract tool shapes from base
    Intersection ///< Common volume only
};

/**
 * @brief Feature that performs multi-body / tube boolean operations (Add, Subtract, Common)
 *
 * Uses BRepAlgoAPI_Fuse, BRepAlgoAPI_Cut, BRepAlgoAPI_Common with non-destructive operands.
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
    const FeatureShapeHistory* shapeHistory() const override { return &m_shapeHistory; }

    // === Boolean Parameters ===

    void setFirstShape(IFeature* feature);
    IFeature* firstShape() const { return m_firstShape; }

    void setSecondShape(IFeature* feature);
    IFeature* secondShape() const { return m_secondShape; }

    void setExtraToolShapes(const std::vector<IFeature*>& tools);
    void addExtraToolShape(IFeature* tool);
    bool removeExtraToolShape(IFeature* tool);
    const std::vector<IFeature*>& extraToolShapes() const noexcept { return m_extraToolShapes; }
    std::vector<IFeature*> allToolFeatureShapes() const;

    void setExternalToolShapes(const std::vector<TopoDS_Shape>& shapes,
                               const std::vector<int>& tubeMemberIds = {},
                               const std::vector<QString>& labels = {});
    const std::vector<TopoDS_Shape>& externalToolShapes() const noexcept { return m_externalToolShapes; }
    const std::vector<int>& externalTubeMemberIds() const noexcept { return m_externalTubeMemberIds; }
    const std::vector<QString>& externalToolLabels() const noexcept { return m_externalToolLabels; }
    bool rebindExternalToolShape(int tubeMemberId, const TopoDS_Shape& shape);

    void setKeepToolBodies(bool keep);
    bool keepToolBodies() const noexcept { return m_keepToolBodies; }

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
    std::vector<IFeature*> m_extraToolShapes;
    std::vector<TopoDS_Shape> m_externalToolShapes;
    std::vector<int> m_externalTubeMemberIds;
    std::vector<QString> m_externalToolLabels;
    bool m_keepToolBodies = false;
    BooleanType m_booleanType = BooleanType::Union;

    TopoDS_Shape m_shape;
    FeatureShapeHistory m_shapeHistory;
};

} // namespace TubeCAD::Model
