// libs/TubeCAD.Model/src/Features/SubDSurfaceFeature.cpp
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include "SubDSurfaceWave2Ops.h"

#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/SurfaceBRep/OcctPatchBridge.h>

#include <BRepCheck_Analyzer.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>

#include <QByteArray>
#include <QCryptographicHash>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace TubeCAD::Model {

namespace {

void hashUint64(QCryptographicHash& h, uint64_t v)
{
    unsigned char buf[8];
    for (int i = 0; i < 8; ++i) {
        buf[i] = static_cast<unsigned char>((v >> (8 * i)) & 0xFFULL);
    }
    h.addData(QByteArrayView(reinterpret_cast<const char*>(buf), 8));
}

void hashInt32(QCryptographicHash& h, int32_t v)
{
    hashUint64(h, static_cast<uint64_t>(static_cast<uint32_t>(v)));
}

void hashDouble(QCryptographicHash& h, double v)
{
    if (v == 0.0) v = 0.0; // canonicalize -0.0
    uint64_t bits = 0;
    static_assert(sizeof(bits) == sizeof(v));
    std::memcpy(&bits, &v, sizeof(bits));
    hashUint64(h, bits);
}

void hashBool(QCryptographicHash& h, bool v)
{
    const char b = v ? 1 : 0;
    h.addData(QByteArrayView(&b, 1));
}

bool shapeHasSolid(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return false;
    TopExp_Explorer exp(shape, TopAbs_SOLID);
    return exp.More() == Standard_True;
}

} // namespace

SubDSurfaceFeature::SubDSurfaceFeature(int id)
    : m_id(id)
    , m_name(QStringLiteral("SubDSurface%1").arg(id))
{
}

void SubDSurfaceFeature::setCage(const SubDCore::SubDCage& cage)
{
    m_cage = cage; m_evaluatedBaseCage.clear(); m_evaluatedSurfaceCage.clear();
    m_isDirty = true; ++m_generationId;
}

void SubDSurfaceFeature::setRoiOptions(const std::optional<SubDCore::SmartRoiOptions>& opts)
{
    m_roiOptions = opts;
    m_isDirty = true;
}

void SubDSurfaceFeature::setQuadRemeshOptions(const std::optional<SubDCore::QuadRemeshOptions>& opts)
{
    m_quadRemeshOptions = opts;
    m_isDirty = true;
}

void SubDSurfaceFeature::setSymmetryPlane(const std::optional<SubDCore::SymmetryPlaneSpec>& spec)
{
    m_symmetryPlane = spec; m_evaluatedBaseCage.clear(); m_evaluatedSurfaceCage.clear();
    m_isDirty = true; ++m_generationId;
}

void SubDSurfaceFeature::setKeepOutRefs(const std::vector<SurfaceKeepOutRef>& refs)
{
    m_keepOutRefs = refs;
}

void SubDSurfaceFeature::setWheelArchParams(const std::optional<SubDCore::WheelArchParams>& params)
{
    m_wheelArchParams = params;
}

void SubDSurfaceFeature::setShrinkWrapOptions(const std::optional<SubDCore::ShrinkWrapOptions>& opts)
{
    m_shrinkWrapOptions = opts;
}

void SubDSurfaceFeature::setThickenEnabled(bool enabled)
{
    if (m_thickenEnabled != enabled) {
        m_thickenEnabled = enabled;
        m_isDirty = true;
        ++m_generationId;
    }
}

void SubDSurfaceFeature::setThickenOptions(const SubDCore::ThickenOptions& opts)
{
    m_thickenOptions = opts;
    m_isDirty = true;
    ++m_generationId;
}

void SubDSurfaceFeature::setConvertOptions(const SurfaceBRep::BRepConversionOptions& opts)
{
    m_convertOptions = opts;
    m_isDirty = true;
    ++m_generationId;
}

void SubDSurfaceFeature::setKeepOpenShell(bool keepOpen)
{
    if (m_keepOpenShell != keepOpen) {
        m_keepOpenShell = keepOpen;
        m_isDirty = true;
        ++m_generationId;
    }
}

void SubDSurfaceFeature::setDraftCheckConfig(const SurfaceDraftCheckConfig& cfg)
{
    m_draftCheckConfig = cfg;
}

void SubDSurfaceFeature::setWave2Ext(const SubDWave2ExtState& ext) { m_wave2Ext = ext; m_evaluatedBaseCage.clear(); m_evaluatedSurfaceCage.clear(); m_isDirty = true; ++m_generationId; }
void SubDSurfaceFeature::setMultiResLod(const std::optional<SubDCore::MultiResLodHierarchy>& lod) { m_wave2Ext.multiResLod = lod; m_evaluatedBaseCage.clear(); m_evaluatedSurfaceCage.clear(); m_isDirty = true; ++m_generationId; }
void SubDSurfaceFeature::setPowerShellOptions(const std::optional<SubDCore::PowerShellOptions>& opts, bool enabled) { m_wave2Ext.powerShellOptions = opts; m_wave2Ext.powerShellEnabled = enabled && opts.has_value(); m_evaluatedBaseCage.clear(); m_evaluatedSurfaceCage.clear(); m_isDirty = true; ++m_generationId; }
void SubDSurfaceFeature::setDimensionConstraints(const std::vector<SubDCore::SubDDimensionConstraint>& c, bool enabled) { m_wave2Ext.dimensionConstraints = c; m_wave2Ext.dimensionsEnabled = enabled && !c.empty(); m_evaluatedBaseCage.clear(); m_evaluatedSurfaceCage.clear(); m_isDirty = true; ++m_generationId; }

SubDCore::SubDCage SubDSurfaceFeature::evaluatedBaseCage() const
{
    if (!m_evaluatedBaseCage.empty()) return m_evaluatedBaseCage;
    if (m_cage.empty() || !m_wave2Ext.dimensionsEnabled || m_wave2Ext.dimensionConstraints.empty()) return m_cage;
    SubDCore::SubDCage baseOut, surfOut;
    double dDist = 0.0, dAng = 0.0; QString diag, err;
    return detail::applyWave2PreThickenPipeline(m_cage, m_wave2Ext, m_symmetryPlane, baseOut, surfOut, dDist, dAng, diag, err) ? baseOut : m_cage;
}

SubDCore::SubDCage SubDSurfaceFeature::evaluatedSurfaceCage() const
{
    if (!m_evaluatedSurfaceCage.empty()) return m_evaluatedSurfaceCage;
    if (m_cage.empty() || (!m_wave2Ext.hasAnyWave2Data() && !m_symmetryPlane.has_value())) return m_cage;
    SubDCore::SubDCage baseOut, surfOut;
    double dDist = 0.0, dAng = 0.0; QString diag, err;
    return detail::applyWave2PreThickenPipeline(m_cage, m_wave2Ext, m_symmetryPlane, baseOut, surfOut, dDist, dAng, diag, err) ? surfOut : m_cage;
}

TopoRole SubDSurfaceFeature::roleFromProvenanceEntry(const SurfaceBRep::FaceProvenanceEntry& entry) noexcept
{
    if (entry.skinLayer == SubDCore::SubDCage::kSkinInner) {
        return TopoRole::SubDInnerSkin;
    }
    if (entry.skinLayer == SubDCore::SubDCage::kSkinRim) {
        return TopoRole::SubDRim;
    }
    if (entry.userRegionId == SubDCore::SubDCage::kRegionFlatPad) {
        return TopoRole::SubDFlatPad;
    }
    if (entry.userRegionId == SubDCore::SubDCage::kRegionFlange) {
        return TopoRole::SubDFlange;
    }
    return TopoRole::SubDOuterSkin;
}

void SubDSurfaceFeature::populateShapeHistoryFromProvenance(
    int featureId,
    const TopoDS_Shape& shape,
    const SurfaceBRep::FaceProvenanceMap& provenance,
    FeatureShapeHistory& outHistory)
{
    outHistory.clear();
    if (shape.IsNull()) return;
    outHistory.recordCreatorFeature(featureId);

    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(shape, TopAbs_FACE, faceMap);
    const int nFaces = faceMap.Extent();
    if (nFaces <= 0) return;

    std::vector<bool> assigned(static_cast<size_t>(nFaces + 1), false);
    for (const auto& entry : provenance) {
        if (entry.faceIndex < 1 || entry.faceIndex > nFaces) continue;
        SemanticFaceKey key;
        key.creatorFeatureId = featureId;
        key.role = roleFromProvenanceEntry(entry);
        key.profileIndex = entry.userRegionId;
        key.sketchEntityId = entry.baseFaceIds.empty() ? entry.faceIndex : entry.baseFaceIds.front();
        key.instanceIndex = -1;
        outHistory.setFaceKey(TopoDS::Face(faceMap(entry.faceIndex)), key);
        assigned[static_cast<size_t>(entry.faceIndex)] = true;
    }
    for (int i = 1; i <= nFaces; ++i) {
        if (assigned[static_cast<size_t>(i)]) continue;
        SemanticFaceKey key;
        key.creatorFeatureId = featureId;
        key.role = TopoRole::SubDOuterSkin;
        key.profileIndex = SubDCore::SubDCage::kRegionDefault;
        key.sketchEntityId = i;
        key.instanceIndex = -1;
        outHistory.setFaceKey(TopoDS::Face(faceMap(i)), key);
    }
}

QString SubDSurfaceFeature::computeCageSha256() const
{
    QCryptographicHash h(QCryptographicHash::Sha256);
    h.addData("TubeCAD.SubDSurfaceFeature.v3");

    const auto& verts = m_cage.vertices();
    hashUint64(h, static_cast<uint64_t>(verts.size()));
    for (const auto& v : verts) {
        hashDouble(h, v.x());
        hashDouble(h, v.y());
        hashDouble(h, v.z());
    }

    const auto& faces = m_cage.faces();
    hashUint64(h, static_cast<uint64_t>(faces.size()));
    for (size_t fi = 0; fi < faces.size(); ++fi) {
        hashUint64(h, static_cast<uint64_t>(faces[fi].size()));
        for (int vi : faces[fi]) hashInt32(h, vi);
        hashInt32(h, m_cage.faceBoundaryGroup(static_cast<int>(fi)));
    }

    std::vector<std::pair<uint64_t, double>> creases(m_cage.edgeCreases().begin(), m_cage.edgeCreases().end());
    std::sort(creases.begin(), creases.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    hashUint64(h, static_cast<uint64_t>(creases.size()));
    for (const auto& kv : creases) {
        hashUint64(h, kv.first);
        hashDouble(h, kv.second);
    }

    std::vector<std::pair<uint64_t, int>> eTags(m_cage.edgeBoundaryTags().begin(), m_cage.edgeBoundaryTags().end());
    std::sort(eTags.begin(), eTags.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    hashUint64(h, static_cast<uint64_t>(eTags.size()));
    for (const auto& kv : eTags) {
        hashUint64(h, kv.first);
        hashInt32(h, kv.second);
    }

    std::vector<int> pinned(m_cage.pinnedVertices().begin(), m_cage.pinnedVertices().end());
    std::sort(pinned.begin(), pinned.end());
    hashUint64(h, static_cast<uint64_t>(pinned.size()));
    for (int vi : pinned) hashInt32(h, vi);

    std::vector<int> freePull(m_cage.freePullVertices().begin(), m_cage.freePullVertices().end());
    std::sort(freePull.begin(), freePull.end());
    hashUint64(h, static_cast<uint64_t>(freePull.size()));
    for (int vi : freePull) hashInt32(h, vi);

    hashBool(h, m_thickenEnabled);
    hashBool(h, m_keepOpenShell);
    if (m_thickenEnabled && !m_keepOpenShell) {
        hashDouble(h, m_thickenOptions.thicknessMm);
        hashBool(h, m_thickenOptions.inward);
        hashDouble(h, m_thickenOptions.maxEvenFactor);
        hashBool(h, m_thickenOptions.enableTukeyFilter);
        hashBool(h, m_thickenOptions.enableSelfIntersectionGuard);
        hashBool(h, m_thickenOptions.flatRim);
        hashDouble(h, m_thickenOptions.rimCreaseSharpness);
        hashInt32(h, static_cast<int32_t>(m_thickenOptions.rimProfile));
        hashDouble(h, m_thickenOptions.moldClearanceOffsetMm);
        hashDouble(h, m_thickenOptions.clampWarnRatio);
    }

    hashInt32(h, static_cast<int32_t>(m_convertOptions.packingMode));
    hashInt32(h, static_cast<int32_t>(m_convertOptions.maxIsolationLevel));
    hashBool(h, m_convertOptions.useInfSharpPatch);
    hashInt32(h, static_cast<int32_t>(m_convertOptions.boundaryMode));
    hashDouble(h, m_convertOptions.sewingToleranceMm);
    hashBool(h, m_convertOptions.enableBfrG1Refinement);
    hashBool(h, m_convertOptions.makeSolidIfClosed);
    hashDouble(h, m_convertOptions.targetEvG1Deg);

    hashBool(h, m_symmetryPlane.has_value());
    if (m_symmetryPlane.has_value()) {
        hashDouble(h, m_symmetryPlane->origin.x());
        hashDouble(h, m_symmetryPlane->origin.y());
        hashDouble(h, m_symmetryPlane->origin.z());
        hashDouble(h, m_symmetryPlane->normal.x());
        hashDouble(h, m_symmetryPlane->normal.y());
        hashDouble(h, m_symmetryPlane->normal.z());
        hashInt32(h, static_cast<int32_t>(m_symmetryPlane->mode));
        hashDouble(h, m_symmetryPlane->weldToleranceMm);
        hashBool(h, m_symmetryPlane->lockG1Tangent);
        hashBool(h, m_symmetryPlane->softClampCenterline);
    }

    detail::appendWave2ExtHash(h, m_wave2Ext);
    return QString::fromLatin1(h.result().toHex());
}

bool SubDSurfaceFeature::hasValidCachedBrep() const
{
    if (m_cachedBrepShape.IsNull() || m_cachedCageSha256.isEmpty()) return false;
    return computeCageSha256() == m_cachedCageSha256;
}

void SubDSurfaceFeature::setCachedBrep(const TopoDS_Shape& shape,
                                       const SurfaceBRep::FaceProvenanceMap& provenance,
                                       const QString& cageSha256,
                                       bool isSolid)
{
    m_cachedBrepShape = shape;
    m_cachedFaceProvenance = provenance;
    m_cachedCageSha256 = cageSha256;
    m_cachedIsSolid = isSolid;
}

void SubDSurfaceFeature::clearCachedBrep()
{
    m_cachedBrepShape = TopoDS_Shape();
    m_cachedFaceProvenance.clear();
    m_cachedCageSha256.clear();
    m_cachedIsSolid = false;
}

bool SubDSurfaceFeature::commitAsyncResult(uint64_t expectedGenerationId,
                                           const SurfaceBRep::BRepConversionResult& result,
                                           const QString& sourceCageSha256)
{
    if (expectedGenerationId != m_generationId) return false;
    if (sourceCageSha256 != computeCageSha256()) return false;
    if (!result.ok || result.shape.IsNull() || !result.isBRepValid) {
        m_isValid = false;
        m_diagnosticCode = QString::fromStdString(result.diagnosticCode.empty()
                                                      ? std::string("ERR_BREP_CONVERT_INVALID")
                                                      : result.diagnosticCode);
        m_errorMessage = QString::fromStdString(result.errorMessage);
        m_invalidFaceIndices = result.invalidFaceIndices;
        return false;
    }

    m_shape = result.shape;
    m_evaluatedBaseCage.clear();
    m_evaluatedSurfaceCage.clear();
    m_isSolid = result.isSolid && !m_keepOpenShell;
    m_faceProvenance = result.faceProvenance;
    populateShapeHistoryFromProvenance(m_id, m_shape, m_faceProvenance, m_shapeHistory);
    setCachedBrep(m_shape, m_faceProvenance, sourceCageSha256, m_isSolid);
    m_lastConvertTimeMs = result.convertTimeMs;
    m_lastRecomputeUsedCache = false;
    m_diagnosticCode.clear();
    m_errorMessage.clear();
    m_invalidFaceIndices.clear();
    m_isValid = true;
    m_isDirty = false;
    return true;
}

bool SubDSurfaceFeature::recompute()
{
    const auto t0 = std::chrono::steady_clock::now();
    m_errorMessage.clear();
    m_diagnosticCode.clear();
    m_invalidFaceIndices.clear();
    m_lastRecomputeUsedCache = false;

    if (m_isSuppressed) {
        m_shape = TopoDS_Shape(); m_shapeHistory.clear(); m_faceProvenance.clear();
        m_evaluatedBaseCage.clear(); m_evaluatedSurfaceCage.clear();
        m_isSolid = false; m_isValid = true; m_isDirty = false;
        return true;
    }

    if (m_cage.empty()) {
        m_shape = TopoDS_Shape(); m_shapeHistory.clear(); m_faceProvenance.clear();
        m_evaluatedBaseCage.clear(); m_evaluatedSurfaceCage.clear();
        m_isSolid = false; m_isValid = false;
        m_diagnosticCode = QStringLiteral("ERR_BREP_CONVERT_INVALID");
        m_errorMessage = QStringLiteral("Sub-D control cage is empty.");
        m_isDirty = false;
        return false;
    }

    // Short-circuit path: restore BOTH m_shape and m_shapeHistory from validated .tcproj v3 cache (< 0.5 s)
    const QString currentSha = computeCageSha256();
    if (!m_cachedBrepShape.IsNull() && !m_cachedCageSha256.isEmpty() && currentSha == m_cachedCageSha256) {
        try {
            // Topology-only BRepCheck (Standard_False) validates structure in < 2 ms without re-projecting
            // thousands of B-spline PCurves, preserving sub-500 ms .tcproj v3 reload for heavy fairings.
            if (BRepCheck_Analyzer(m_cachedBrepShape, Standard_False).IsValid() == Standard_True) {
                m_shape = m_cachedBrepShape;
                m_evaluatedBaseCage.clear();
                m_evaluatedSurfaceCage.clear();
                m_isSolid = m_cachedIsSolid && !m_keepOpenShell && shapeHasSolid(m_shape);
                m_faceProvenance = m_cachedFaceProvenance;
                populateShapeHistoryFromProvenance(m_id, m_shape, m_faceProvenance, m_shapeHistory);
                m_isValid = true;
                m_isDirty = false;
                m_lastRecomputeUsedCache = true;
                m_lastConvertTimeMs = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - t0).count();
                return true;
            }
        } catch (const Standard_Failure&) {
            // Fall through to full deterministic rebuild from SubDCage
        }
        clearCachedBrep();
    }

    // 1. Validate cage topology & self-intersection before B-Rep conversion
    SubDCore::CageTopologyStats stats;
    std::string topoErr;
    if (!m_cage.validate(stats, &topoErr)) {
        m_shape = TopoDS_Shape();
        m_shapeHistory.clear();
        m_faceProvenance.clear();
        m_isSolid = false;
        m_isValid = false;
        m_diagnosticCode = QStringLiteral("ERR_SUBD_SELF_INTERSECT");
        m_errorMessage = QString::fromStdString(topoErr);
        m_isDirty = false;
        return false;
    }

    const auto selfCheck = SubDCore::SubDTopologyOps::checkSelfIntersection(m_cage);
    if (!selfCheck.ok) {
        m_shape = TopoDS_Shape();
        m_shapeHistory.clear();
        m_faceProvenance.clear();
        m_isSolid = false;
        m_isValid = false;
        m_diagnosticCode = QString::fromStdString(selfCheck.diagnosticCode.empty()
                                                      ? std::string("ERR_SUBD_SELF_INTERSECT")
                                                      : selfCheck.diagnosticCode);
        m_errorMessage = QString::fromStdString(selfCheck.errorMessage);
        m_invalidFaceIndices = selfCheck.invalidFaceIndices;
        m_isDirty = false;
        return false;
    }

    // 2. Apply Wave 2 pipeline (DimensionConstraints -> MultiResLod -> Live Symmetry -> PowerShell / Thicken)
    m_evaluatedBaseCage.clear();
    m_evaluatedSurfaceCage.clear();
    m_lastDimDistResMm = 0.0;
    m_lastDimAngleResDeg = 0.0;
    if (!detail::applyWave2PreThickenPipeline(
            m_cage, m_wave2Ext, m_symmetryPlane,
            m_evaluatedBaseCage, m_evaluatedSurfaceCage,
            m_lastDimDistResMm, m_lastDimAngleResDeg,
            m_diagnosticCode, m_errorMessage)) {
        m_shape = TopoDS_Shape(); m_shapeHistory.clear(); m_faceProvenance.clear();
        m_isSolid = false; m_isValid = false; m_isDirty = false;
        return false;
    }

    SubDCore::SubDCage evalCage = m_evaluatedSurfaceCage;
    if (!m_keepOpenShell && m_wave2Ext.powerShellEnabled && m_wave2Ext.powerShellOptions.has_value()) {
        if (!detail::applyWave2PowerShell(evalCage, *m_wave2Ext.powerShellOptions, evalCage, m_diagnosticCode, m_errorMessage)) {
            m_shape = TopoDS_Shape(); m_shapeHistory.clear(); m_faceProvenance.clear();
            m_isSolid = false; m_isValid = false; m_isDirty = false;
            return false;
        }
    } else if (m_thickenEnabled && !m_keepOpenShell) {
        SubDCore::CageTopologyStats evalStats;
        evalCage.validate(evalStats);
        if (evalStats.isOpenManifold) {
            const auto thRes = SubDCore::SubDCageThickener::thicken(evalCage, m_thickenOptions);
            if (!thRes.ok) {
                m_shape = TopoDS_Shape(); m_shapeHistory.clear(); m_faceProvenance.clear();
                m_isSolid = false; m_isValid = false;
                m_diagnosticCode = QStringLiteral("ERR_BREP_CONVERT_INVALID");
                m_errorMessage = QString::fromStdString(thRes.errorMessage);
                m_isDirty = false;
                return false;
            }
            if (thRes.warnClamped && !thRes.diagnosticCode.empty()) {
                m_diagnosticCode = QString::fromStdString(thRes.diagnosticCode);
            }
            evalCage = thRes.closedCage;
        }
    }

    // 3. Exact OpenSubdiv Bfr -> OCCT B-Rep conversion with 100% FaceProvenanceMap
    SurfaceBRep::BRepConversionOptions convOpts = m_convertOptions;
    if (m_keepOpenShell) {
        convOpts.makeSolidIfClosed = false;
    }

    SurfaceBRep::OcctPatchBridge bridge;
    const SurfaceBRep::BRepConversionResult conv = bridge.convert(evalCage, convOpts);
    if (!conv.ok || conv.shape.IsNull() || !conv.isBRepValid) {
        m_shape = TopoDS_Shape();
        m_shapeHistory.clear();
        m_faceProvenance.clear();
        m_isSolid = false;
        m_isValid = false;
        m_diagnosticCode = QString::fromStdString(conv.diagnosticCode.empty()
                                                      ? std::string("ERR_BREP_CONVERT_INVALID")
                                                      : conv.diagnosticCode);
        m_errorMessage = QString::fromStdString(conv.errorMessage);
        m_invalidFaceIndices = conv.invalidFaceIndices;
        m_isDirty = false;
        return false;
    }

    m_shape = conv.shape;
    m_isSolid = conv.isSolid && !m_keepOpenShell;
    m_faceProvenance = conv.faceProvenance;
    populateShapeHistoryFromProvenance(m_id, m_shape, m_faceProvenance, m_shapeHistory);
    setCachedBrep(m_shape, m_faceProvenance, currentSha, m_isSolid);

    m_lastConvertTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    m_isValid = true;
    m_isDirty = false;
    return true;
}

} // namespace TubeCAD::Model
