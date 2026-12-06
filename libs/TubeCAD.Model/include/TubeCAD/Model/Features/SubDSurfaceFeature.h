// libs/TubeCAD.Model/include/TubeCAD/Model/Features/SubDSurfaceFeature.h
// Layer 2 Native Path A Sub-D Surface / Fairing Feature in PartDocument (ZERO QtGui/VTK).
#pragma once

#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/SubDCore/IQuadRemeshAdapter.h>
#include <TubeCAD/SubDCore/ScanSmartRoiOps.h>
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>
#include <TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h>
#include <TubeCAD/SurfaceBRep/ISubDToBRepBridge.h>

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <cstdint>
#include <optional>
#include <vector>

namespace TubeCAD::Model {

struct SurfaceKeepOutRef {
    int sourceObjectId = -1;
    QString label;
    double minClearanceMm = 15.0;
    bool enabled = true;
};

struct SurfaceDraftCheckConfig {
    bool enabled = false;
    Eigen::Vector3d pullDir = Eigen::Vector3d::UnitZ();
    double minDraftDeg = 2.0;
};

class SubDSurfaceFeature : public IFeature {
public:
    explicit SubDSurfaceFeature(int id);
    ~SubDSurfaceFeature() override = default;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return QStringLiteral("SubDSurfaceFeature"); }
    std::vector<int> dependencies() const override { return {}; }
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

    // === Sub-D Control Cage ===
    const SubDCore::SubDCage& cage() const noexcept { return m_cage; }
    SubDCore::SubDCage& mutableCage() noexcept { m_isDirty = true; ++m_generationId; return m_cage; }
    void setCage(const SubDCore::SubDCage& cage);

    // === Recipes (Serialized in .tcproj v3) ===
    void setRoiOptions(const std::optional<SubDCore::SmartRoiOptions>& opts);
    const std::optional<SubDCore::SmartRoiOptions>& roiOptions() const noexcept { return m_roiOptions; }

    void setQuadRemeshOptions(const std::optional<SubDCore::QuadRemeshOptions>& opts);
    const std::optional<SubDCore::QuadRemeshOptions>& quadRemeshOptions() const noexcept { return m_quadRemeshOptions; }

    void setSymmetryPlane(const std::optional<SubDCore::SymmetryPlaneSpec>& spec);
    const std::optional<SubDCore::SymmetryPlaneSpec>& symmetryPlane() const noexcept { return m_symmetryPlane; }

    void setKeepOutRefs(const std::vector<SurfaceKeepOutRef>& refs);
    const std::vector<SurfaceKeepOutRef>& keepOutRefs() const noexcept { return m_keepOutRefs; }

    void setWheelArchParams(const std::optional<SubDCore::WheelArchParams>& params);
    const std::optional<SubDCore::WheelArchParams>& wheelArchParams() const noexcept { return m_wheelArchParams; }

    void setShrinkWrapOptions(const std::optional<SubDCore::ShrinkWrapOptions>& opts);
    const std::optional<SubDCore::ShrinkWrapOptions>& shrinkWrapOptions() const noexcept { return m_shrinkWrapOptions; }

    void setThickenEnabled(bool enabled);
    bool thickenEnabled() const noexcept { return m_thickenEnabled; }
    void setThickenOptions(const SubDCore::ThickenOptions& opts);
    const SubDCore::ThickenOptions& thickenOptions() const noexcept { return m_thickenOptions; }

    void setConvertOptions(const SurfaceBRep::BRepConversionOptions& opts);
    const SurfaceBRep::BRepConversionOptions& convertOptions() const noexcept { return m_convertOptions; }

    void setKeepOpenShell(bool keepOpen);
    bool keepOpenShell() const noexcept { return m_keepOpenShell; }

    void setDraftCheckConfig(const SurfaceDraftCheckConfig& cfg);
    const SurfaceDraftCheckConfig& draftCheckConfig() const noexcept { return m_draftCheckConfig; }

    // === Outputs & Diagnostics ===
    bool isSolid() const noexcept { return m_isSolid; }
    bool isOpenShell() const noexcept { return !m_shape.IsNull() && !m_isSolid; }
    const QString& diagnosticCode() const noexcept { return m_diagnosticCode; }
    const std::vector<int>& invalidFaceIndices() const noexcept { return m_invalidFaceIndices; }
    const SurfaceBRep::FaceProvenanceMap& faceProvenance() const noexcept { return m_faceProvenance; }
    double lastConvertTimeMs() const noexcept { return m_lastConvertTimeMs; }
    bool lastRecomputeUsedCache() const noexcept { return m_lastRecomputeUsedCache; }

    // === .tcproj v3 Cache Short-Circuit & Provenance Restore ===
    QString computeCageSha256() const;
    bool hasValidCachedBrep() const;
    void setCachedBrep(const TopoDS_Shape& shape,
                       const SurfaceBRep::FaceProvenanceMap& provenance,
                       const QString& cageSha256,
                       bool isSolid);
    void clearCachedBrep();
    const TopoDS_Shape& cachedBrepShape() const noexcept { return m_cachedBrepShape; }
    const SurfaceBRep::FaceProvenanceMap& cachedFaceProvenance() const noexcept { return m_cachedFaceProvenance; }
    const QString& cachedCageSha256() const noexcept { return m_cachedCageSha256; }
    bool cachedIsSolid() const noexcept { return m_cachedIsSolid; }

    // === Async Background B-Rep Conversion Commit ===
    uint64_t generationId() const noexcept { return m_generationId; }
    uint64_t bumpGenerationId() noexcept { return ++m_generationId; }
    bool commitAsyncResult(uint64_t expectedGenerationId,
                           const SurfaceBRep::BRepConversionResult& result,
                           const QString& sourceCageSha256);

    static TopoRole roleFromProvenanceEntry(const SurfaceBRep::FaceProvenanceEntry& entry) noexcept;
    static void populateShapeHistoryFromProvenance(int featureId,
                                                   const TopoDS_Shape& shape,
                                                   const SurfaceBRep::FaceProvenanceMap& provenance,
                                                   FeatureShapeHistory& outHistory);

private:
    int m_id = 0;
    QString m_name;
    bool m_isDirty = true;
    bool m_isValid = false;
    bool m_isSuppressed = false;
    QString m_errorMessage;
    QString m_diagnosticCode;
    std::vector<int> m_invalidFaceIndices;

    SubDCore::SubDCage m_cage;
    std::optional<SubDCore::SmartRoiOptions> m_roiOptions;
    std::optional<SubDCore::QuadRemeshOptions> m_quadRemeshOptions;
    std::optional<SubDCore::SymmetryPlaneSpec> m_symmetryPlane;
    std::vector<SurfaceKeepOutRef> m_keepOutRefs;
    std::optional<SubDCore::WheelArchParams> m_wheelArchParams;
    std::optional<SubDCore::ShrinkWrapOptions> m_shrinkWrapOptions;
    bool m_thickenEnabled = false;
    SubDCore::ThickenOptions m_thickenOptions;
    SurfaceBRep::BRepConversionOptions m_convertOptions;
    bool m_keepOpenShell = false;
    SurfaceDraftCheckConfig m_draftCheckConfig;

    TopoDS_Shape m_shape;
    bool m_isSolid = false;
    SurfaceBRep::FaceProvenanceMap m_faceProvenance;
    FeatureShapeHistory m_shapeHistory;
    double m_lastConvertTimeMs = 0.0;
    bool m_lastRecomputeUsedCache = false;

    TopoDS_Shape m_cachedBrepShape;
    SurfaceBRep::FaceProvenanceMap m_cachedFaceProvenance;
    QString m_cachedCageSha256;
    bool m_cachedIsSolid = false;

    uint64_t m_generationId = 1;
};

} // namespace TubeCAD::Model
