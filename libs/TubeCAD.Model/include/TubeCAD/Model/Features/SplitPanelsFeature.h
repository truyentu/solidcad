// libs/TubeCAD.Model/include/TubeCAD/Model/Features/SplitPanelsFeature.h
// Layer 2 Native Path A Multi-Panel Split + Gap Feature wrapping OcctSurfaceTrimSplitOps (Spike P5).
#pragma once

#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h>

#include <Eigen/Core>
#include <QHash>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <cstdint>
#include <vector>

namespace TubeCAD::Model {

class Sketch;

class SplitPanelsFeature : public IFeature {
public:
    explicit SplitPanelsFeature(int id);
    ~SplitPanelsFeature() override = default;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("SplitPanelsFeature"); }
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

    void setSplitSketch(Sketch* sketch);
    Sketch* splitSketch() const noexcept { return m_splitSketch; }

    void setExplicitCurves(const SurfaceBRep::ProjectionPlaneFrame& plane,
                           const std::vector<SurfaceBRep::SketchCurve2D>& curves);
    const SurfaceBRep::ProjectionPlaneFrame& explicitPlane() const noexcept { return m_explicitPlane; }
    const std::vector<SurfaceBRep::SketchCurve2D>& explicitCurves() const noexcept { return m_explicitCurves; }

    void setProjectionMode(SurfaceBRep::ProjectionDirectionMode mode);
    SurfaceBRep::ProjectionDirectionMode projectionMode() const noexcept { return m_projectionMode; }

    void setCustomDirection(const Eigen::Vector3d& dir);
    const Eigen::Vector3d& customDirection() const noexcept { return m_customDirection; }

    void setPanelGapMm(double gapMm);
    double panelGapMm() const noexcept { return m_panelGapMm; }

    void setCornerJoinStyle(SurfaceBRep::CornerJoinStyle style);
    SurfaceBRep::CornerJoinStyle cornerJoinStyle() const noexcept { return m_cornerJoinStyle; }

    void setFuzzyTolMm(double tolMm);
    double fuzzyTolMm() const noexcept { return m_fuzzyTolMm; }

    // Persistent Panel UID signatures (serialized in .tcproj v3)
    void setPreviousPanels(const std::vector<SurfaceBRep::PanelSignature>& sigs, uint64_t nextUidSeed);
    const std::vector<SurfaceBRep::PanelSignature>& previousPanels() const noexcept { return m_previousPanels; }
    uint64_t nextUidSeed() const noexcept { return m_nextUidSeed; }

    // === Outputs & Diagnostics ===
    bool applyPrecomputedResult(const SurfaceBRep::SplitPanelsResult& res);
    void setPanelCustomName(uint64_t panelUid, const QString& name);
    QString panelCustomName(uint64_t panelUid) const;
    const QHash<uint64_t, QString>& panelCustomNames() const noexcept { return m_panelCustomNames; }
    const std::vector<SurfaceBRep::SplitPanelPiece>& panels() const noexcept { return m_panels; }
    const SurfaceBRep::SplitPanelPiece* findPanelByUid(uint64_t panelUid) const noexcept;
    const QString& diagnosticCode() const noexcept { return m_diagnosticCode; }
    const std::vector<Eigen::Vector3d>& openEndpointLocations3D() const noexcept { return m_openEndpointLocations3D; }
    const std::vector<Eigen::Vector2d>& openEndpointLocations2D() const noexcept { return m_openEndpointLocations2D; }
    double measuredGapMinMm() const noexcept { return m_measuredGapMinMm; }
    double measuredGapMeanMm() const noexcept { return m_measuredGapMeanMm; }
    double measuredGapMaxMm() const noexcept { return m_measuredGapMaxMm; }

private:
    int m_id = 0;
    QString m_name;
    bool m_isDirty = true;
    bool m_isValid = false;
    bool m_isSuppressed = false;
    QString m_errorMessage;
    QString m_diagnosticCode;

    IFeature* m_targetBody = nullptr;
    Sketch* m_splitSketch = nullptr;
    SurfaceBRep::ProjectionPlaneFrame m_explicitPlane;
    std::vector<SurfaceBRep::SketchCurve2D> m_explicitCurves;
    SurfaceBRep::ProjectionDirectionMode m_projectionMode = SurfaceBRep::ProjectionDirectionMode::Bidirectional;
    Eigen::Vector3d m_customDirection = Eigen::Vector3d::UnitZ();
    double m_panelGapMm = 4.0;
    SurfaceBRep::CornerJoinStyle m_cornerJoinStyle = SurfaceBRep::CornerJoinStyle::Round;
    double m_fuzzyTolMm = 1e-3;

    std::vector<SurfaceBRep::PanelSignature> m_previousPanels;
    uint64_t m_nextUidSeed = 1;
    QHash<uint64_t, QString> m_panelCustomNames;

    TopoDS_Shape m_shape;
    std::vector<SurfaceBRep::SplitPanelPiece> m_panels;
    FeatureShapeHistory m_shapeHistory;
    std::vector<Eigen::Vector3d> m_openEndpointLocations3D;
    std::vector<Eigen::Vector2d> m_openEndpointLocations2D;
    double m_measuredGapMinMm = 0.0;
    double m_measuredGapMeanMm = 0.0;
    double m_measuredGapMaxMm = 0.0;
};

} // namespace TubeCAD::Model
