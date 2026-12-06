// libs/TubeCAD.Model/include/TubeCAD/Model/Features/FilletFeature.h
#pragma once

#include "IFeature.h"
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <QString>
#include <vector>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Edge.hxx>

namespace TubeCAD::Model {

enum class FilletMode {
    ConstantRadius = 0,
    FullRound = 1
};

/**
 * @brief Feature that adds constant-radius or Full Round (3-face) fillets to a solid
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
    const FeatureShapeHistory* shapeHistory() const override { return &m_shapeHistory; }

    // === Fillet Parameters ===
    void setBaseFeature(IFeature* feature);
    IFeature* baseFeature() const { return m_baseFeature; }

    void setRadius(double radius);
    double radius() const { return m_radius; }

    void addEdge(const TopoDS_Edge& edge);
    const std::vector<TopoDS_Edge>& edges() const { return m_edges; }

    void setFilletAllEdges(bool all);
    bool isFilletAllEdges() const { return m_filletAllEdges; }

    void clearEdges();

    void setEdgeRefs(const std::vector<TopoRef>& refs);
    const std::vector<TopoRef>& edgeRefs() const { return m_edgeRefs; }

    void setTangentPropagation(bool enabled);
    bool isTangentPropagation() const { return m_tangentPropagation; }

    void setFilletMode(FilletMode mode);
    FilletMode filletMode() const noexcept { return m_filletMode; }

    void setFullRoundFaceRefs(const std::vector<TopoRef>& faceRefs);
    const std::vector<TopoRef>& fullRoundFaceRefs() const noexcept { return m_fullRoundFaceRefs; }

    int unresolvedEdgeRefCount() const { return m_unresolvedEdgeRefCount; }
    const TopoDS_Shape& generatedFacesCompound() const { return m_generatedFaces; }

private:
    int m_id;
    QString m_name;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    IFeature* m_baseFeature = nullptr;
    double m_radius = 2.0;
    std::vector<TopoDS_Edge> m_edges;
    std::vector<TopoRef> m_edgeRefs;
    FilletMode m_filletMode = FilletMode::ConstantRadius;
    std::vector<TopoRef> m_fullRoundFaceRefs;
    bool m_filletAllEdges = false;
    bool m_tangentPropagation = true;
    int m_unresolvedEdgeRefCount = 0;

    TopoDS_Shape m_shape;
    TopoDS_Shape m_generatedFaces;
    FeatureShapeHistory m_shapeHistory;
};

} // namespace TubeCAD::Model
