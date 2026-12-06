// libs/TubeCAD.App/tools/scan/ScanDatumFitTools.cpp
// Layer-4 FitPlane tool with live cyan inlier highlight + shared anti-bleed helpers (ZERO VTK / ZERO QtWidgets).

#include "ScanDatumTools.h"

#include <TubeCAD/Scan/ScanPrimitiveFitter.h>
#include <TubeCAD/Scan/ScanRegionGrowing.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>
#include <utility>

namespace TubeCAD::App {

namespace {

constexpr double kPi = 3.14159265358979323846;

double safeScale(const ScanSessionState& s) noexcept
{
    return (s.transform.isValid() && s.transform.scale > 1e-12) ? s.transform.scale : 1.0;
}

Scan::QueryFilter buildStaticFilter(const ScanSessionState& s) noexcept
{
    Scan::QueryFilter f;
    if (s.cropActive && s.cropBox.valid) f.cropBox = &s.cropBox;
    if (!s.hiddenTriangleFlags.empty()) f.hiddenFlags = &s.hiddenTriangleFlags;
    return f;
}

bool buildAntiBleedCamera(const ScanSessionState& s, double maxFacingDeg, Scan::AntiBleedCamera& out) noexcept
{
    if (!s.lastCameraOriginRaw || !s.lastCameraDirRaw) return false;
    if (!s.lastCameraOriginRaw->allFinite() || !s.lastCameraDirRaw->allFinite() || s.lastCameraDirRaw->squaredNorm() <= 1e-24) return false;
    out.cameraOrigin = *s.lastCameraOriginRaw;
    out.viewToCameraDir = -s.lastCameraDirRaw->normalized();
    out.maxFacingAngleDeg = maxFacingDeg;
    out.checkFrontSurfaceOcclusion = true;
    out.occlusionToleranceMm = 0.5 / safeScale(s);
    return true;
}

Eigen::Vector3d rawTriNormal(const Scan::ImmutableRawMesh& mesh, uint32_t triIdx) noexcept
{
    if (static_cast<uint64_t>(triIdx) >= mesh.triangleCount()) return Eigen::Vector3d::Zero();
    const float* fn = mesh.faceNormalData();
    if (fn && mesh.faceNormalFloatCount() >= (static_cast<size_t>(triIdx) + 1ULL) * 3ULL) {
        const Eigen::Vector3d n(fn[triIdx * 3ULL], fn[triIdx * 3ULL + 1ULL], fn[triIdx * 3ULL + 2ULL]);
        if (n.allFinite() && n.squaredNorm() > 1e-24) return n.normalized();
    }
    const float* v = mesh.vertexData() + static_cast<size_t>(triIdx) * 9ULL;
    const Eigen::Vector3d n = Eigen::Vector3d(v[3] - v[0], v[4] - v[1], v[5] - v[2])
        .cross(Eigen::Vector3d(v[6] - v[0], v[7] - v[1], v[8] - v[2]));
    return (n.squaredNorm() > 1e-24) ? n.normalized() : Eigen::Vector3d::Zero();
}

Eigen::Vector3d rawTriCentroid(const Scan::ImmutableRawMesh& mesh, uint32_t triIdx) noexcept
{
    const float* v = mesh.vertexData() + static_cast<size_t>(triIdx) * 9ULL;
    return Eigen::Vector3d(
        (double(v[0]) + double(v[3]) + double(v[6])) / 3.0,
        (double(v[1]) + double(v[4]) + double(v[7])) / 3.0,
        (double(v[2]) + double(v[5]) + double(v[8])) / 3.0);
}

Eigen::Vector3d orthoAxis(const Eigen::Vector3d& axis, const Eigen::Vector3d& normal) noexcept
{
    Eigen::Vector3d u = axis - axis.dot(normal) * normal;
    if (u.squaredNorm() <= 1e-12) {
        u = ((std::abs(normal.z()) < 0.9) ? Eigen::Vector3d::UnitZ() : Eigen::Vector3d::UnitX()).cross(normal);
    }
    return (u.squaredNorm() > 1e-12) ? u.normalized() : Eigen::Vector3d::UnitX();
}

class AddDatumAxisCommand : public QUndoCommand {
public:
    AddDatumAxisCommand(std::weak_ptr<ScanSessionState> state, QString name,
                        const Eigen::Vector3d& origin, const Eigen::Vector3d& dir, double radiusMm, QString kind)
        : QUndoCommand(QStringLiteral("Add %1").arg(name))
        , m_state(std::move(state)), m_name(std::move(name)), m_kind(std::move(kind))
        , m_origin(origin), m_dir(dir), m_radiusMm(radiusMm) {}

    void redo() override
    {
        if (auto s = m_state.lock(); s && s->onDatumAxisAdded) {
            m_datumId = s->onDatumAxisAdded(m_name, m_origin, m_dir, m_radiusMm, m_kind);
        }
    }
    void undo() override
    {
        if (auto s = m_state.lock(); s && m_datumId >= 0 && s->onDatumAxisRemoved) {
            s->onDatumAxisRemoved(m_datumId);
            m_datumId = -1;
        }
    }

private:
    std::weak_ptr<ScanSessionState> m_state;
    QString m_name, m_kind;
    Eigen::Vector3d m_origin, m_dir;
    double m_radiusMm = 0.0;
    int m_datumId = -1;
};

} // namespace

std::unique_ptr<QUndoCommand> makeAddDatumAxisCommand(std::weak_ptr<ScanSessionState> state,
                                                      QString name, const Eigen::Vector3d& origin,
                                                      const Eigen::Vector3d& dir, double radiusMm, QString kind)
{
    return std::make_unique<AddDatumAxisCommand>(std::move(state), std::move(name), origin, dir, radiusMm, std::move(kind));
}

std::vector<uint32_t> collectScanBrushTriangles(const ScanSessionState& s, const std::vector<Eigen::Vector3d>& seedsRaw,
                                                double rawRadius, double maxFacingDeg, size_t minNeeded, size_t maxTris)
{
    if (!s.hasRawMesh() || !s.bvh || s.bvh->empty() || seedsRaw.empty()) return {};
    const Scan::QueryFilter filter = buildStaticFilter(s);
    Scan::AntiBleedCamera cam;
    const bool hasCam = buildAntiBleedCamera(s, maxFacingDeg, cam);

    auto runPass = [&](const Scan::AntiBleedCamera* camPtr) {
        std::unordered_set<uint32_t> seen;
        std::vector<uint32_t> out;
        Scan::PaintBrushOptions opts{&filter, camPtr, maxTris};
        for (const auto& seed : seedsRaw) {
            for (uint32_t t : Scan::paintBrushSelect(*s.rawMesh, *s.bvh, seed, rawRadius, opts)) {
                if (seen.insert(t).second) { out.push_back(t); if (out.size() >= maxTris) return out; }
            }
        }
        return out;
    };
    if (hasCam) {
        if (auto r = runPass(&cam); r.size() >= minNeeded) return r;
        cam.checkFrontSurfaceOcclusion = false;
        if (auto r = runPass(&cam); r.size() >= minNeeded) return r;
    }
    return runPass(nullptr);
}

// === 1. FitPlaneTool (datum.fit_plane) ===

FitPlaneTool::FitPlaneTool(std::shared_ptr<ScanSessionState> state) : ScanDatumToolBase(std::move(state)) {}

CommandDescriptor FitPlaneTool::descriptor() const
{
    return {QStringLiteral("datum.fit_plane"), QStringLiteral("Fit Plane"), WorkflowTab::DatumSTL,
            QStringLiteral("Fit (STL)"), QStringLiteral("fit_plane"), QString(),
            QStringLiteral("Fit robust Huber IRLS datum plane from STL scan surface"), false};
}

PropertySchema FitPlaneTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(PickSlotField{QStringLiteral("pick_region"), QStringLiteral("Click Surface"), kScanMeshSelectionMask, 0, 12, false});
    schema.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Selection"),
        {QStringLiteral("Magic Wand"), QStringLiteral("Paint Brush"), QStringLiteral("3-Point")}, m_modeIndex});
    schema.addField(NumericExprField{QStringLiteral("radius"), QStringLiteral("Search R"), QStringLiteral("mm"), 2.0, 200.0, 5.0, m_searchRadiusMm});
    schema.addField(NumericExprField{QStringLiteral("angle"), QStringLiteral("Max Angle"), QStringLiteral("deg"), 1.0, 60.0, 1.0, m_maxAngleDeg});
    schema.addField(LiveMetricBanner{QStringLiteral("fit_status"), QStringLiteral("Fit Plane"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void FitPlaneTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; onCancel();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Fit Plane: click a scan surface, then click OK or '\u2713 & Sketch Slice'"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void FitPlaneTool::onEntityPicked(const PickHit& hit)
{
    if (!m_state || !m_state->hasRawMesh()) return;
    const Eigen::Vector3d worldPt(hit.worldX, hit.worldY, hit.worldZ);
    if (!worldPt.allFinite()) return;
    if (m_modeIndex == 2) {
        if (m_pickedWorldPts.size() >= 12ULL) m_pickedWorldPts.clear();
        m_pickedWorldPts.push_back(worldPt);
        m_pickCount = static_cast<int>(m_pickedWorldPts.size());
    } else {
        std::optional<uint32_t> tri;
        if (hit.entityId >= 0 && static_cast<uint64_t>(hit.entityId) < m_state->rawMesh->triangleCount()) tri = static_cast<uint32_t>(hit.entityId);
        else if (m_state->lastPickedTriangle && *m_state->lastPickedTriangle < m_state->rawMesh->triangleCount()) tri = m_state->lastPickedTriangle;
        if (m_modeIndex == 0 || m_seedRawPts.size() >= 12ULL) { m_seedRawPts.clear(); m_seedTris.clear(); }
        m_seedRawPts.push_back(m_state->transform.worldToRaw(worldPt));
        m_seedTris.push_back(tri);
        m_pickCount = static_cast<int>(m_seedRawPts.size());
    }
    recomputeFit();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void FitPlaneTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("mode")) {
        if (const auto* idx = std::get_if<int>(&value)) m_modeIndex = std::clamp(*idx, 0, 2);
        onCancel();
    } else if (key == QLatin1String("radius")) {
        m_searchRadiusMm = parseScanNumericProperty(value, QStringLiteral("mm"), m_radiusValid);
        if (m_radiusValid) m_searchRadiusMm = std::clamp(m_searchRadiusMm, 2.0, 200.0);
        recomputeFit();
    } else if (key == QLatin1String("angle")) {
        m_maxAngleDeg = parseScanNumericProperty(value, QStringLiteral("deg"), m_angleValid);
        if (m_angleValid) m_maxAngleDeg = std::clamp(m_maxAngleDeg, 1.0, 60.0);
        recomputeFit();
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void FitPlaneTool::recomputeFit()
{
    m_hasFit = false; m_fitError.clear();
    if (m_state) m_state->clearInlierHighlight();
    if (!m_state || !m_state->hasRawMesh()) return;
    if (m_modeIndex == 2) {
        DatumDraftPreview prev;
        for (size_t i = 0; i < m_pickedWorldPts.size(); ++i) prev.points.push_back({QStringLiteral("P%1").arg(i + 1ULL), m_pickedWorldPts[i], false});
        if (m_pickedWorldPts.size() < 3ULL) { m_state->setDatumDraftPreview(std::move(prev)); return; }
        const auto res = Scan::fitPlaneIrls(m_pickedWorldPts);
        if (!res.valid) { m_fitError = QString::fromStdString(res.errorCode); m_state->setDatumDraftPreview(std::move(prev)); return; }
        m_originWorld = res.origin; m_normalWorld = res.normal.normalized();
        m_uWorld = orthoAxis(res.uAxis, m_normalWorld);
        m_rmsMm = res.rmsErrorMm; m_inlierRatio = res.inlierRatio; m_inlierCount = res.inlierCount;
        m_hasFit = true;
        prev.plane = fittedPlaneWorld();
        prev.planeLabel = QStringLiteral("Preview: Fitted Plane");
        m_state->setDatumDraftPreview(std::move(prev));
        return;
    }
    if (m_seedRawPts.empty() || !m_state->bvh || m_state->bvh->empty()) return;
    const auto& raw = *m_state->rawMesh;
    const auto& bvh = *m_state->bvh;
    const double scale = safeScale(*m_state), rawRadius = m_searchRadiusMm / scale;
    const Scan::QueryFilter filter = buildStaticFilter(*m_state);
    Scan::AntiBleedCamera cam;
    const bool hasCam = buildAntiBleedCamera(*m_state, 75.0, cam);

    std::vector<uint32_t> tris;
    Eigen::Vector3d seedNormal = Eigen::Vector3d::Zero();
    if (m_modeIndex == 0) {
        uint32_t seedTri = 0U;
        bool hasSeed = false;
        if (!m_seedTris.empty() && m_seedTris.back()) { seedTri = *m_seedTris.back(); hasSeed = true; }
        else if (Scan::ClosestPointHit cp; bvh.closestPoint(m_seedRawPts.back(), cp, std::numeric_limits<double>::infinity(), &filter)) {
            seedTri = cp.triangleIndex; hasSeed = true;
        }
        if (hasSeed) seedNormal = rawTriNormal(raw, seedTri);
        if (hasSeed && raw.triangleCount() <= 200000ULL) {
            if (!m_state->adjacency || m_state->adjacency->triangleCount() != raw.triangleCount()) {
                m_state->adjacency = std::make_shared<Scan::TriangleAdjacency>(Scan::TriangleAdjacency::build(raw));
            }
            Scan::MagicWandOptions mw{m_maxAngleDeg, std::min(8.0, m_maxAngleDeg), 1.5 / scale, &filter, hasCam ? &cam : nullptr, 200000ULL};
            tris = Scan::magicWandSelect(raw, bvh, *m_state->adjacency, seedTri, mw);
        }
        if (tris.size() < 3ULL) {
            const auto brush = collectScanBrushTriangles(*m_state, {m_seedRawPts.back()}, rawRadius, 75.0, 3ULL, 60000ULL);
            if (seedNormal.squaredNorm() > 0.5) {
                const double cosMax = std::cos(m_maxAngleDeg * (kPi / 180.0));
                std::vector<uint32_t> kept;
                for (uint32_t t : brush) if (rawTriNormal(raw, t).dot(seedNormal) >= cosMax) kept.push_back(t);
                tris = (kept.size() >= 3ULL) ? std::move(kept) : brush;
            } else { tris = brush; }
        }
    } else {
        tris = collectScanBrushTriangles(*m_state, m_seedRawPts, rawRadius, 75.0, 3ULL, 60000ULL);
    }
    if (tris.empty()) { m_fitError = QStringLiteral("NO_TRIANGLES_SELECTED"); return; }

    std::vector<Eigen::Vector3d> rawPts;
    Scan::collectUniqueVerticesFromTriangles(raw, tris, rawPts, nullptr);
    Scan::PlaneFitOptions opts;
    opts.minSigmaMm = 0.02 / scale;
    if (hasCam) opts.preferredNormalHint = cam.viewToCameraDir;
    else if (seedNormal.squaredNorm() > 0.5) opts.preferredNormalHint = seedNormal;

    const auto res = Scan::fitPlaneIrls(rawPts, opts);
    if (!res.valid) { m_fitError = QString::fromStdString(res.errorCode); return; }
    m_originWorld = m_state->transform.rawToWorld(res.origin);
    m_normalWorld = m_state->transform.rawNormalToWorld(res.normal);
    if (m_normalWorld.squaredNorm() <= 1e-12) m_normalWorld = res.normal.normalized();
    m_uWorld = orthoAxis(m_state->transform.rawNormalToWorld(res.uAxis), m_normalWorld);
    m_rmsMm = res.rmsErrorMm * scale; m_inlierRatio = res.inlierRatio; m_inlierCount = res.inlierCount;
    m_hasFit = true;

    // B4-04: Highlight planar inlier triangles in live cyan overlay on the STL mesh.
    const Eigen::Vector3d rawN = (res.normal.squaredNorm() > 1e-12) ? res.normal.normalized() : Eigen::Vector3d::UnitZ();
    const double planeTolRaw = std::max(0.5 / scale, 2.5 * res.rmsErrorMm);
    std::vector<uint32_t> inlierTris;
    inlierTris.reserve(tris.size());
    for (uint32_t t : tris) {
        if (static_cast<uint64_t>(t) >= raw.triangleCount()) continue;
        if (std::abs((rawTriCentroid(raw, t) - res.origin).dot(rawN)) <= planeTolRaw) {
            inlierTris.push_back(t);
        }
    }
    if (inlierTris.size() < 3ULL) inlierTris = tris;
    m_state->setInlierHighlight(std::move(inlierTris));

    DatumDraftPreview prev;
    prev.plane = fittedPlaneWorld();
    prev.planeLabel = QStringLiteral("Preview: Fitted Plane (RMS %1 mm)").arg(m_rmsMm, 0, 'f', 2);
    m_state->setDatumDraftPreview(std::move(prev));
}

ValidationSummary FitPlaneTool::validate() const
{
    if (!m_state || !m_state->hasRawMesh()) return ValidationSummary::error(QStringLiteral("NO_SCAN"), QStringLiteral("Import an STL scan before fitting a plane."));
    if (!m_radiusValid || !m_angleValid) return ValidationSummary::error(QStringLiteral("INVALID_PARAM"), QStringLiteral("Search radius and max angle must be valid."));
    if (!m_hasFit) {
        if (!m_fitError.isEmpty()) return ValidationSummary::error(m_fitError, QStringLiteral("Plane fit failed (%1).").arg(m_fitError));
        return ValidationSummary::error(QStringLiteral("NEED_SURFACE_PICK"),
            m_modeIndex == 2 ? QStringLiteral("Pick at least 3 non-collinear points on the scan.") : QStringLiteral("Click a planar surface on the STL scan."));
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> FitPlaneTool::commit()
{
    if (!isReadyToPreview() || !m_state) return nullptr;
    m_state->clearDatumDraftPreview();
    m_state->clearInlierHighlight();
    return makeAddDatumPlaneCommand(m_state, nextUniqueDatumPlaneName(m_state->partDocument.data(), QStringLiteral("Fitted Plane")), fittedPlaneWorld(), true);
}

void FitPlaneTool::onCancel()
{
    m_pickCount = 0; m_pickedWorldPts.clear(); m_seedRawPts.clear(); m_seedTris.clear();
    m_hasFit = false; m_fitError.clear();
    if (m_state) {
        m_state->clearDatumDraftPreview();
        m_state->clearInlierHighlight();
    }
}

QString FitPlaneTool::liveMetricText() const
{
    if (!m_state || !m_state->hasRawMesh()) return QStringLiteral("No scan loaded");
    if (m_hasFit) {
        return QStringLiteral("RMS: %1 mm | Inliers: %2% (%3 pts)")
            .arg(m_rmsMm, 0, 'f', 2).arg(std::lround(m_inlierRatio * 100.0)).arg(static_cast<qulonglong>(m_inlierCount));
    }
    if (!m_fitError.isEmpty()) return QStringLiteral("Fit failed: %1").arg(m_fitError);
    return (m_modeIndex == 2 && m_pickCount > 0) ? QStringLiteral("Picked %1/3 points").arg(m_pickCount) : QStringLiteral("Click a surface on the STL scan");
}

DiagnosticSeverity FitPlaneTool::liveMetricSeverity() const { return !m_fitError.isEmpty() ? DiagnosticSeverity::Error : DiagnosticSeverity::Info; }

} // namespace TubeCAD::App
