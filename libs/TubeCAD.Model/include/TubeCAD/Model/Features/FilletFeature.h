// libs/TubeCAD.Model/include/TubeCAD/Model/Features/FilletFeature.h
#pragma once

#include "IFeature.h"
#include <QString>
#include <vector>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Edge.hxx>

namespace TubeCAD::Model {

/**
 * @brief Feature that adds fillets (rounded edges) to a solid
 *
 * Uses BRepFilletAPI_MakeFillet to round selected edges.
 */
class FilletFeature : public IFeature {
public:
    FilletFeature(int id);
    ~FilletFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return "FilletFeature"; }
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

    // === Fillet Parameters ===

    /**
     * @brief Set the base feature to fillet
     */
    void setBaseFeature(IFeature* feature);
    IFeature* baseFeature() const { return m_baseFeature; }

    /**
     * @brief Set fillet radius
     */
    void setRadius(double radius);
    double radius() const { return m_radius; }

    /**
     * @brief Add edge to fillet (by edge shape)
     */
    void addEdge(const TopoDS_Edge& edge);

    /**
     * @brief Fillet all edges
     */
    void setFilletAllEdges(bool all);
    bool isFilletAllEdges() const { return m_filletAllEdges; }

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
    double m_radius = 2.0;  // Default 2mm
    std::vector<TopoDS_Edge> m_edges;
    bool m_filletAllEdges = false;

    TopoDS_Shape m_shape;
};

} // namespace TubeCAD::Model
