// libs/TubeCAD.Model/include/TubeCAD/Model/Features/SurfaceTrimFeature.h
// Layer 2 Native Path A Surface Trim Feature wrapping OcctSurfaceTrimSplitOps (Spike P5).
#pragma once

#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h>

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

class Sketch;

class SurfaceTrimFeature : public IFeature {
public:
    explicit SurfaceTrimFeature(int id);
    ~SurfaceTrimFeature() override = default;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("SurfaceTrimFeature"); }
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
    void setTargetBody(IFeature* target);
    IFeature* targetBody() const noexcept { return m_targetBody; }

    void setTrimSketch(Sketch* sketch);
    Sketch* trimSketch() const noexcept { return m_trimSketch; }

    void setExplicitCurves(const SurfaceBRep::ProjectionPlaneFrame& plane,
                           const std::vector<SurfaceBRep::SketchCurve2D>& curves);
    const SurfaceBRep::ProjectionPlaneFrame& explicitPlane() const noexcept { return m_explicitPlane; }
    const std::vector<SurfaceBRep::SketchCurve2D>& explicitCurves() const noexcept { return m_explicitCurves; }

    void setProjectionMode(SurfaceBRep::ProjectionDirectionMode mode);
    SurfaceBRep::ProjectionDirectionMode projectionMode() const noexcept { return m_projectionMode; }

    void setCustomDirection(const Eigen::Vector3d& dir);
    const Eigen::Vector3d& customDirection() const noexcept { return m_customDirection; }

    void setTrimAction(SurfaceBRep::TrimActionMode action);
    SurfaceBRep::TrimActionMode trimAction() const noexcept { return m_trimAction; }

    void setSelectionPoints3D(const std::vector<Eigen::Vector3d>& pts);
    const std::vector<Eigen::Vector3d>& selectionPoints3D() const noexcept { return m_selectionPoints3D; }

    void setKeepSidePositive2D(bool keepPos);
    bool keepSidePositive2D() const noexcept { return m_keepSidePositive2D; }

    void setFuzzyTolMm(double tolMm);
    double fuzzyTolMm() const noexcept { return m_fuzzyTolMm; }

    void setCheckBoundarySpan(bool check);
    bool checkBoundarySpan() const noexcept { return m_checkBoundarySpan; }

    // === Outputs & Diagnostics ===
    bool applyPrecomputedResult(const SurfaceBRep::TrimBySketchResult& res);
    bool isSolid() const noexcept { return m_isSolid; }
    bool isOpenShell() const noexcept { return !m_shape.IsNull() && !m_isSolid; }
    const QString& diagnosticCode() const noexcept { return m_diagnosticCode; }
    const std::vector<Eigen::Vector3d>& openEndpointLocations3D() const noexcept { return m_openEndpointLocations3D; }
    const std::vector<Eigen::Vector2d>& openEndpointLocations2D() const noexcept { return m_openEndpointLocations2D; }
    const std::vector<TopoDS_Shape>& cutBoundaryEdges() const noexcept { return m_cutBoundaryEdges; }
    int keptPieceCount() const noexcept { return m_keptPieceCount; }
    int discardedPieceCount() const noexcept { return m_discardedPieceCount; }

    // Shared helper for extracting analytic Line/Arc/Circle/chained curves from 2D Sketch
    static bool extractProjectionCurvesFromSketch(
        const Sketch& sketch,
        SurfaceBRep::ProjectionPlaneFrame& outFrame,
        std::vector<SurfaceBRep::SketchCurve2D>& outCurves);

private:
    int m_id = 0;
    QString m_name;
    bool m_isDirty = true;
    bool m_isValid = false;
    bool m_isSuppressed = false;
    QString m_errorMessage;
    QString m_diagnosticCode;

    IFeature* m_targetBody = nullptr;
    Sketch* m_trimSketch = nullptr;
    SurfaceBRep::ProjectionPlaneFrame m_explicitPlane;
    std::vector<SurfaceBRep::SketchCurve2D> m_explicitCurves;
    SurfaceBRep::ProjectionDirectionMode m_projectionMode = SurfaceBRep::ProjectionDirectionMode::Bidirectional;
    Eigen::Vector3d m_customDirection = Eigen::Vector3d::UnitZ();
    SurfaceBRep::TrimActionMode m_trimAction = SurfaceBRep::TrimActionMode::KeepSelected;
    std::vector<Eigen::Vector3d> m_selectionPoints3D;
    bool m_keepSidePositive2D = true;
    double m_fuzzyTolMm = 1e-3;
    bool m_checkBoundarySpan = true;

    TopoDS_Shape m_shape;
    bool m_isSolid = false;
    FeatureShapeHistory m_shapeHistory;
    std::vector<Eigen::Vector3d> m_openEndpointLocations3D;
    std::vector<Eigen::Vector2d> m_openEndpointLocations2D;
    std::vector<TopoDS_Shape> m_cutBoundaryEdges;
    int m_keptPieceCount = 0;
    int m_discardedPieceCount = 0;
};

} // namespace TubeCAD::Model
