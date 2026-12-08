// libs/TubeCAD.Model/include/TubeCAD/Model/Features/SubD3DCurveFeature.h
// Layer 2 Native Path A Sub-D 3D Curve Feature (TopoDS_Wire C2 cubic B-Spline, ZERO QtGui/VTK).
// Feeds directly into SweepFeature::setPathEdgeRefs(...) and auto-updates when parent SubDSurfaceFeature changes.
#pragma once

#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/SurfaceBRep/OcctSubD3DCurveExtractor.h>

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Wire.hxx>

#include <vector>

namespace TubeCAD::Model {

class SubDSurfaceFeature;

class SubD3DCurveFeature : public IFeature {
public:
    explicit SubD3DCurveFeature(int id);
    ~SubD3DCurveFeature() override = default;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("SubD3DCurveFeature"); }
    std::vector<int> dependencies() const override;
    bool recompute() override;
    bool isDirty() const override { return m_isDirty; }
    void setDirty(bool dirty) override { m_isDirty = dirty; }
    bool isValid() const override { return m_isValid; }
    QString errorMessage() const override { return m_errorMessage; }

    // === IFeature ===
    const TopoDS_Shape& shape() const override { return m_shape; }
    bool hasShape() const override { return !m_shape.IsNull(); }
    const FeatureShapeHistory* shapeHistory() const override { return &m_shapeHistory; }
    bool isSuppressed() const override { return m_isSuppressed; }
    void setSuppressed(bool suppressed) override { m_isSuppressed = suppressed; }

    // === Inputs ===
    void setSourceFeature(SubDSurfaceFeature* source);
    SubDSurfaceFeature* sourceFeature() const noexcept { return m_sourceFeature; }

    void setSelectedEdges(const std::vector<SubDCore::EdgePair>& edges);
    const std::vector<SubDCore::EdgePair>& selectedEdges() const noexcept { return m_selectedEdges; }

    void setExtractOptions(const SurfaceBRep::SubD3DCurveExtractOptions& opts);
    const SurfaceBRep::SubD3DCurveExtractOptions& extractOptions() const noexcept { return m_extractOptions; }

    void setUseActiveLodCage(bool useLod);
    bool useActiveLodCage() const noexcept { return m_useActiveLodCage; }

    // === Outputs & SweepFeature Bridge ===
    const TopoDS_Wire& wire() const noexcept { return m_wire; }
    bool isClosed() const noexcept { return m_isClosed; }
    int edgeCount() const noexcept { return m_edgeCount; }
    double totalLengthMm() const noexcept { return m_totalLengthMm; }
    double maxDeviationMm() const noexcept { return m_maxDeviationMm; }
    const std::vector<SubDCore::EdgePair>& orderedEdges() const noexcept { return m_orderedEdges; }
    const std::vector<int>& sharpCornerVertexIndices() const noexcept { return m_sharpCornerVertexIndices; }
    const std::vector<Eigen::Vector3d>& sharpCornerPoints3D() const noexcept { return m_sharpCornerPoints3D; }
    const QString& diagnosticCode() const noexcept { return m_diagnosticCode; }

    // Captures ordered TopoRef (TopoRole::GenericEdge) list ready for SweepFeature::setPathEdgeRefs(...)
    std::vector<TopoRef> capturePathEdgeRefs() const;

private:
    int m_id = 0;
    QString m_name;
    bool m_isDirty = true;
    bool m_isValid = false;
    bool m_isSuppressed = false;
    QString m_errorMessage;
    QString m_diagnosticCode;

    SubDSurfaceFeature* m_sourceFeature = nullptr;
    std::vector<SubDCore::EdgePair> m_selectedEdges;
    SurfaceBRep::SubD3DCurveExtractOptions m_extractOptions;
    bool m_useActiveLodCage = false;

    TopoDS_Shape m_shape;
    TopoDS_Wire m_wire;
    FeatureShapeHistory m_shapeHistory;
    bool m_isClosed = false;
    int m_edgeCount = 0;
    double m_totalLengthMm = 0.0;
    double m_maxDeviationMm = 0.0;
    std::vector<SubDCore::EdgePair> m_orderedEdges;
    std::vector<int> m_sharpCornerVertexIndices;
    std::vector<Eigen::Vector3d> m_sharpCornerPoints3D;
};

} // namespace TubeCAD::Model
