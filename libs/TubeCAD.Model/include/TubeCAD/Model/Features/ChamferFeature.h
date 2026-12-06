// libs/TubeCAD.Model/include/TubeCAD/Model/Features/ChamferFeature.h
#pragma once

#include "IFeature.h"
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <Eigen/Core>
#include <QString>
#include <vector>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Edge.hxx>

namespace TubeCAD::Model {

enum class ChamferMode {
    Symmetric = 0,
    TwoDistances = 1,
    DistanceAngle = 2
};

/**
 * @brief Feature that adds symmetric, D1xD2, or Distance x Angle chamfers to a solid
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
    const FeatureShapeHistory* shapeHistory() const override { return &m_shapeHistory; }

    // === Chamfer Parameters ===
    void setBaseFeature(IFeature* feature);
    IFeature* baseFeature() const { return m_baseFeature; }

    void setDistance(double distance);
    double distance() const { return m_distance; }

    void setSymmetricDistance(double distance);
    void setDistance2(double distance);
    double distance2() const { return m_distance2; }
    bool hasExplicitDistance2() const { return m_hasExplicitDistance2; }

    void setChamferMode(ChamferMode mode);
    ChamferMode chamferMode() const noexcept { return m_chamferMode; }
    void setAngleDeg(double angleDeg);
    double angleDeg() const noexcept { return m_angleDeg; }

    static bool computeSetbackArrow(const TopoDS_Shape& shape,
                                    const TopoDS_Edge& edge,
                                    bool flipFaces,
                                    Eigen::Vector3d& outMidpoint,
                                    Eigen::Vector3d& outSetbackDir);

    void setFlipFaces(bool flip);
    bool isFlipFaces() const { return m_flipFaces; }

    void addEdge(const TopoDS_Edge& edge);
    const std::vector<TopoDS_Edge>& edges() const { return m_edges; }

    void setChamferAllEdges(bool all);
    bool isChamferAllEdges() const { return m_chamferAllEdges; }

    void clearEdges();

    void setEdgeRefs(const std::vector<TopoRef>& refs);
    const std::vector<TopoRef>& edgeRefs() const { return m_edgeRefs; }

    void setTangentPropagation(bool enabled);
    bool isTangentPropagation() const { return m_tangentPropagation; }

    int unresolvedEdgeRefCount() const { return m_unresolvedEdgeRefCount; }
    const TopoDS_Shape& generatedFacesCompound() const { return m_generatedFaces; }

private:
    int m_id;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    IFeature* m_baseFeature = nullptr;
    double m_distance = 2.0;
    double m_distance2 = 2.0;
    bool m_hasExplicitDistance2 = false;
    ChamferMode m_chamferMode = ChamferMode::Symmetric;
    double m_angleDeg = 45.0;
    bool m_flipFaces = false;
    std::vector<TopoDS_Edge> m_edges;
    std::vector<TopoRef> m_edgeRefs;
    bool m_chamferAllEdges = false;
    bool m_tangentPropagation = true;
    int m_unresolvedEdgeRefCount = 0;

    TopoDS_Shape m_shape;
    TopoDS_Shape m_generatedFaces;
    FeatureShapeHistory m_shapeHistory;
};

} // namespace TubeCAD::Model
