// libs/TubeCAD.Model/include/TubeCAD/Model/Features/ChamferFeature.h
#pragma once

#include "IFeature.h"
#include <QString>
#include <vector>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Edge.hxx>

namespace TubeCAD::Model {

/**
 * @brief Feature that adds chamfers (beveled edges) to a solid
 *
 * Uses BRepFilletAPI_MakeChamfer to bevel selected edges.
 */
class ChamferFeature : public IFeature {
public:
    ChamferFeature(int id);
    ~ChamferFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return "ChamferFeature"; }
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

    // === Chamfer Parameters ===

    /**
     * @brief Set the base feature to chamfer
     */
    void setBaseFeature(IFeature* feature);
    IFeature* baseFeature() const { return m_baseFeature; }

    /**
     * @brief Set chamfer distance
     */
    void setDistance(double distance);
    double distance() const { return m_distance; }

    /**
     * @brief Set second distance for asymmetric chamfer
     */
    void setDistance2(double distance);
    double distance2() const { return m_distance2; }

    /**
     * @brief Add edge to chamfer (by edge shape)
     */
    void addEdge(const TopoDS_Edge& edge);

    /**
     * @brief Chamfer all edges
     */
    void setChamferAllEdges(bool all);
    bool isChamferAllEdges() const { return m_chamferAllEdges; }

    /**
     * @brief Clear edge selection
     */
    void clearEdges();

private:
    int m_id;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    IFeature* m_baseFeature = nullptr;
    double m_distance = 2.0;   // Default 2mm
    double m_distance2 = 2.0;  // Same as distance for symmetric
    std::vector<TopoDS_Edge> m_edges;
    bool m_chamferAllEdges = false;

    TopoDS_Shape m_shape;
};

} // namespace TubeCAD::Model
