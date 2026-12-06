// libs/TubeCAD.App/tools/scan/ScanCylinderStudTools.cpp
// Layer-4 FitCylinder & StudBolt tools with live inlier highlight & axis span projection (ZERO VTK / ZERO QtWidgets).

#include "ScanDatumTools.h"

#include <TubeCAD/Scan/ScanPrimitiveFitter.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace TubeCAD::App {

namespace {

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

QString threadFromDiaMm(double diaMm)
{
    static constexpr std::pair<double, const char*> kStd[] = {
        {5.0, "M5"}, {6.0, "M6"}, {8.0, "M8"}, {10.0, "M10"},
        {12.0, "M12"}, {14.0, "M14"}, {16.0, "M16"}, {20.0, "M20"}};
    const char* best = nullptr;
    double bestDiff = 1.25;
    for (const auto& [nom, lbl] : kStd) {
        if (const double d = std::abs(diaMm - nom); d < bestDiff) { bestDiff = d; best = lbl; }
    }
    return best ? QString::fromLatin1(best) : QString();
}

Eigen::Vector3d triangleCentroidRaw(const Scan::ImmutableRawMesh& mesh, uint32_t triIdx) noexcept
{
    const float* v = mesh.vertexData() + static_cast<size_t>(triIdx) * 9ULL;
    return Eigen::Vector3d(
        (double(v[0]) + double(v[3]) + double(v[6])) / 3.0,
        (double(v[1]) + double(v[4]) + double(v[7])) / 3.0,
        (double(v[2]) + double(v[5]) + double(v[8])) / 3.0);
}

} // namespace

// === 1. FitCylinderTool (datum.fit_cylinder) ===

FitCylinderTool::FitCylinderTool(std::shared_ptr<ScanSessionState> state) : ScanDatumToolBase(std::move(state)) {}

CommandDescriptor FitCylinderTool::descriptor() const
{
    return {QStringLiteral("datum.fit_cylinder"), QStringLiteral("Fit Cylinder"), WorkflowTab::DatumSTL,
            QStringLiteral("Fit (STL)"), QStringLiteral("fit_cylinder"), QString(),
            QStringLiteral("Fit tube or cylindrical axis via RANSAC + Levenberg-Marquardt"), false};
}

PropertySchema FitCylinderTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(PickSlotField{QStringLiteral("pick_tube"), QStringLiteral("Click Cylinder"), kScanMeshSelectionMask, 0, 8, false});
    schema.addField(NumericExprField{QStringLiteral("search_r"), QStringLiteral("Search Radius"), QStringLiteral("mm"), 5.0, 250.0, 5.0, m_searchRadiusMm});
    schema.addField(NumericExprField{QStringLiteral("lock_d"), QStringLiteral("Lock Dia (0=Auto)"), QStringLiteral("mm"), 0.0, 500.0, 1.0, m_lockDiaMm});
    schema.addField(LiveMetricBanner{QStringLiteral("cyl_status"), QStringLiteral("Fit Cylinder"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void FitCylinderTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; onCancel();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Fit Cylinder: click a tube on the STL scan, then OK or '\u2713 & Build Tube'"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void FitCylinderTool::onEntityPicked(const PickHit& hit)
{
    if (!m_state || !m_state->hasRawMesh()) return;
    const Eigen::Vector3d worldPt(hit.worldX, hit.worldY, hit.worldZ);
    if (!worldPt.allFinite()) return;
    if (m_seedRawPts.size() >= 8ULL) m_seedRawPts.clear();
    m_seedRawPts.push_back(m_state->transform.worldToRaw(worldPt));
    recomputeFit();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void FitCylinderTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("search_r")) {
        m_searchRadiusMm = parseScanNumericProperty(value, QStringLiteral("mm"), m_radiusValid);
        if (m_radiusValid) m_searchRadiusMm = std::clamp(m_searchRadiusMm, 5.0, 250.0);
        recomputeFit();
    } else if (key == QLatin1String("lock_d")) {
        m_lockDiaMm = parseScanNumericProperty(value, QStringLiteral("mm"), m_lockDiaValid);
        if (m_lockDiaValid) m_lockDiaMm = std::clamp(m_lockDiaMm, 0.0, 500.0);
        recomputeFit();
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void FitCylinderTool::recomputeFit()
{
    m_hasFit = false; m_fitError.clear(); m_warningCode.clear();
    if (m_state) { m_state->clearInlierHighlight(); m_state->clearDatumDraftPreview(); }
    if (!m_state || !m_state->hasRawMesh() || !m_state->bvh || m_state->bvh->empty() || m_seedRawPts.empty()) return;

    const auto& raw = *m_state->rawMesh;
    const double scale = safeScale(*m_state);
    const auto tris = collectScanBrushTriangles(*m_state, m_seedRawPts, m_searchRadiusMm / scale, 85.0, 12ULL, 60000ULL);
    if (tris.size() < 6ULL) { m_fitError = QStringLiteral("INSUFFICIENT_MESH"); return; }

    std::vector<Eigen::Vector3d> pts, norms;
    Scan::collectUniqueVerticesFromTriangles(raw, tris, pts, &norms);
    Scan::CylinderFitOptions opts;
    opts.distanceThresholdMm = 1.5 / scale; opts.minRadiusMm = 0.5 / scale; opts.maxRadiusMm = 5000.0 / scale;
    opts.lockedRadiusMm = (m_lockDiaMm > 1e-6) ? (m_lockDiaMm * 0.5 / scale) : 0.0;
    const auto res = Scan::fitCylinderRansacLm(pts, norms, opts);
    if (!res.valid) { m_fitError = QString::fromStdString(res.errorCode); return; }

    m_axisOriginWorld = m_state->transform.rawToWorld(res.axisOrigin);
    m_axisDirWorld = m_state->transform.rawNormalToWorld(res.axisDirection);
    if (m_axisDirWorld.squaredNorm() <= 1e-12) m_axisDirWorld = res.axisDirection.normalized();
    else m_axisDirWorld.normalize();
    m_radiusMm = res.radiusMm * scale; m_rmsMm = res.rmsErrorMm * scale; m_arcDeg = res.arcCoverageDeg;
    m_warningCode = QString::fromStdString(res.warningCode);

    // Filter inlier triangles & project vertices onto fitted world axis for exact [sMin, sMax] span (B4-04)
    const Eigen::Vector3d rawDir = (res.axisDirection.squaredNorm() > 1e-12) ? res.axisDirection.normalized() : Eigen::Vector3d::UnitZ();
    const double radialTolRaw = std::max(1.5 / scale, 3.0 * res.rmsErrorMm);
    std::vector<uint32_t> inlierTris;
    inlierTris.reserve(tris.size());
    for (uint32_t t : tris) {
        if (static_cast<uint64_t>(t) >= raw.triangleCount()) continue;
        const Eigen::Vector3d rel = triangleCentroidRaw(raw, t) - res.axisOrigin;
        const double radialDist = (rel - rel.dot(rawDir) * rawDir).norm();
        if (std::abs(radialDist - res.radiusMm) <= radialTolRaw) inlierTris.push_back(t);
    }
    if (inlierTris.size() < 6ULL) inlierTris = tris;

    double sMin = std::numeric_limits<double>::infinity();
    double sMax = -std::numeric_limits<double>::infinity();
    for (uint32_t t : inlierTris) {
        const float* v = raw.vertexData() + static_cast<size_t>(t) * 9ULL;
        for (int k = 0; k < 3; ++k) {
            const Eigen::Vector3d wp = m_state->transform.rawToWorld({v[k * 3], v[k * 3 + 1], v[k * 3 + 2]});
            const double s = (wp - m_axisOriginWorld).dot(m_axisDirWorld);
            sMin = std::min(sMin, s);
            sMax = std::max(sMax, s);
        }
    }
    if (!std::isfinite(sMin) || !std::isfinite(sMax)) { sMin = -25.0; sMax = 25.0; }
    if (sMax - sMin < 50.0) {
        const double mid = 0.5 * (sMin + sMax);
        sMin = mid - 25.0;
        sMax = mid + 25.0;
    }
    m_axisStartWorld = m_axisOriginWorld + sMin * m_axisDirWorld;
    m_axisEndWorld = m_axisOriginWorld + sMax * m_axisDirWorld;
    m_hasFit = true;

    m_state->setInlierHighlight(std::move(inlierTris));
    DatumDraftPreview prev;
    prev.segments.push_back({m_axisStartWorld, m_axisEndWorld,
        QStringLiteral("Cyl \u00D8%1 mm (L=%2 mm)").arg(m_radiusMm * 2.0, 0, 'f', 1).arg(sMax - sMin, 0, 'f', 0), false});
    prev.points.push_back({QStringLiteral("Start"), m_axisStartWorld, true});
    prev.points.push_back({QStringLiteral("End"), m_axisEndWorld, true});
    m_state->setDatumDraftPreview(std::move(prev));
}

ValidationSummary FitCylinderTool::validate() const
{
    if (!m_state || !m_state->hasRawMesh()) return ValidationSummary::error(QStringLiteral("NO_SCAN"), QStringLiteral("Import an STL scan before fitting a cylinder."));
    if (!m_radiusValid || !m_lockDiaValid) return ValidationSummary::error(QStringLiteral("INVALID_PARAM"), QStringLiteral("Search radius and diameter must be valid."));
    if (!m_hasFit) {
        return !m_fitError.isEmpty()
            ? ValidationSummary::error(m_fitError, QStringLiteral("Cylinder fit failed (%1).").arg(m_fitError))
            : ValidationSummary::error(QStringLiteral("NEED_CYLINDER_PICK"), QStringLiteral("Click a tube or cylindrical scan region."));
    }
    if (m_warningCode == QLatin1String("WARN_LOW_ARC_COVERAGE")) {
        ValidationSummary warn = ValidationSummary::ok();
        warn.diagnostics.push_back({DiagnosticSeverity::Warning, m_warningCode,
            QStringLiteral("Low arc coverage (%1 deg < 60 deg) \u2014 consider locking diameter or picking more of the tube.").arg(m_arcDeg, 0, 'f', 1)});
        return warn;
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> FitCylinderTool::commit()
{
    if (!isReadyToPreview() || !m_state) return nullptr;
    m_state->clearInlierHighlight();
    m_state->clearDatumDraftPreview();
    return makeAddDatumAxisCommand(m_state, QStringLiteral("Cyl Axis (OD %1)").arg(m_radiusMm * 2.0, 0, 'f', 1),
        m_axisOriginWorld, m_axisDirWorld, m_radiusMm, QStringLiteral("cylinder"));
}

void FitCylinderTool::onCancel()
{
    m_seedRawPts.clear();
    m_hasFit = false;
    m_fitError.clear();
    m_warningCode.clear();
    if (m_state) {
        m_state->clearInlierHighlight();
        m_state->clearDatumDraftPreview();
    }
}

QString FitCylinderTool::liveMetricText() const
{
    if (!m_state || !m_state->hasRawMesh()) return QStringLiteral("No scan loaded");
    if (m_hasFit) {
        const double len = (m_axisEndWorld - m_axisStartWorld).norm();
        return QStringLiteral("OD %1 mm | L %2 mm | Arc %3\u00B0 | RMS %4 mm")
            .arg(m_radiusMm * 2.0, 0, 'f', 1).arg(len, 0, 'f', 0).arg(m_arcDeg, 0, 'f', 0).arg(m_rmsMm, 0, 'f', 2);
    }
    return !m_fitError.isEmpty() ? QStringLiteral("Fit failed: %1").arg(m_fitError) : QStringLiteral("Click a tube or cylindrical scan region");
}

DiagnosticSeverity FitCylinderTool::liveMetricSeverity() const
{
    if (!m_fitError.isEmpty()) return DiagnosticSeverity::Error;
    return (m_warningCode == QLatin1String("WARN_LOW_ARC_COVERAGE")) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

// === 2. StudBoltTool (datum.stud_bolt) ===

StudBoltTool::StudBoltTool(std::shared_ptr<ScanSessionState> state) : ScanDatumToolBase(std::move(state)) {}

CommandDescriptor StudBoltTool::descriptor() const
{
    return {QStringLiteral("datum.stud_bolt"), QStringLiteral("Stud / Bolt"), WorkflowTab::DatumSTL,
            QStringLiteral("Fit (STL)"), QStringLiteral("measure"), QString(),
            QStringLiteral("1-click stud/bolt extractor intersecting shaft axis with base flange"), false};
}

PropertySchema StudBoltTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(PickSlotField{QStringLiteral("pick_stud"), QStringLiteral("Click Stud"), kScanMeshSelectionMask, 0, 1, false});
    schema.addField(NumericExprField{QStringLiteral("search_r"), QStringLiteral("Search Radius"), QStringLiteral("mm"), 8.0, 80.0, 2.0, m_searchRadiusMm});
    schema.addField(LiveMetricBanner{QStringLiteral("stud_status"), QStringLiteral("Stud/Bolt"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void StudBoltTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; onCancel();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Stud/Bolt: 1-click on bolt/stud shaft to extract base + axis"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void StudBoltTool::onEntityPicked(const PickHit& hit)
{
    if (!m_state || !m_state->hasRawMesh()) return;
    const Eigen::Vector3d worldPt(hit.worldX, hit.worldY, hit.worldZ);
    if (!worldPt.allFinite()) return;
    m_seedRawPt = m_state->transform.worldToRaw(worldPt);
    m_hasSeed = true; recomputeFit();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void StudBoltTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("search_r")) {
        m_searchRadiusMm = parseScanNumericProperty(value, QStringLiteral("mm"), m_radiusValid);
        if (m_radiusValid) m_searchRadiusMm = std::clamp(m_searchRadiusMm, 8.0, 80.0);
        recomputeFit();
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void StudBoltTool::recomputeFit()
{
    m_hasFit = false; m_fitError.clear(); m_threadLabel.clear();
    if (!m_state || !m_state->hasRawMesh() || !m_state->bvh || m_state->bvh->empty() || !m_hasSeed) return;
    const double scale = safeScale(*m_state);
    Scan::QueryFilter filter = buildStaticFilter(*m_state);
    if (m_state->lastCameraDirRaw && m_state->lastCameraDirRaw->allFinite() &&
        m_state->lastCameraDirRaw->squaredNorm() > 1e-24) {
        filter.frontFacingOnly = true;
        filter.viewToCameraDir = -m_state->lastCameraDirRaw->normalized();
    }
    Scan::StudBoltOptions opts;
    opts.searchRadiusMm = m_searchRadiusMm / scale;
    opts.minShaftRadiusMm = 1.5 / scale; opts.maxShaftRadiusMm = 20.0 / scale;
    opts.shaftDistanceTolMm = 0.8 / scale; opts.fallbackShaftDistanceTolMm = 1.5 / scale;
    opts.shaftRefineMarginMm = 2.0 / scale; opts.baseRadialClearanceMm = 0.5 / scale;
    opts.baseMinSigmaMm = 0.02 / scale; opts.filter = &filter;
    auto res = Scan::extractStudBolt(*m_state->rawMesh, *m_state->bvh, m_seedRawPt, opts);
    if (!res.valid && filter.frontFacingOnly) {
        filter.frontFacingOnly = false;
        res = Scan::extractStudBolt(*m_state->rawMesh, *m_state->bvh, m_seedRawPt, opts);
    }
    if (!res.valid) { m_fitError = QString::fromStdString(res.errorCode); return; }
    m_baseWorld = m_state->transform.rawToWorld(res.basePoint);
    m_axisWorld = m_state->transform.rawNormalToWorld(res.axisDirection);
    if (m_axisWorld.squaredNorm() <= 1e-12) m_axisWorld = res.axisDirection.normalized();
    m_shaftRadiusMm = res.shaftRadiusMm * scale; m_rmsMm = res.shaftRmsMm * scale;
    m_threadLabel = (std::abs(scale - 1.0) > 1e-6) ? threadFromDiaMm(m_shaftRadiusMm * 2.0) : QString::fromStdString(res.suggestedThread);
    m_hasFit = true;
}

ValidationSummary StudBoltTool::validate() const
{
    if (!m_state || !m_state->hasRawMesh()) return ValidationSummary::error(QStringLiteral("NO_SCAN"), QStringLiteral("Import an STL scan before extracting a stud/bolt."));
    if (!m_radiusValid) return ValidationSummary::error(QStringLiteral("INVALID_PARAM"), QStringLiteral("Search radius must be valid."));
    if (!m_hasFit) {
        return !m_fitError.isEmpty()
            ? ValidationSummary::error(m_fitError, QStringLiteral("Stud/Bolt extraction failed (%1).").arg(m_fitError))
            : ValidationSummary::error(QStringLiteral("NEED_STUD_PICK"), QStringLiteral("Click on a bolt or stud shaft on the scan."));
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> StudBoltTool::commit()
{
    if (!isReadyToPreview() || !m_state) return nullptr;
    const QString name = m_threadLabel.isEmpty()
        ? QStringLiteral("Stud (%1%2)").arg(QChar(0x00D8)).arg(m_shaftRadiusMm * 2.0, 0, 'f', 1)
        : QStringLiteral("Stud %1").arg(m_threadLabel);
    return makeAddDatumAxisCommand(m_state, name, m_baseWorld, m_axisWorld, m_shaftRadiusMm, QStringLiteral("stud"));
}

void StudBoltTool::onCancel() { m_hasSeed = false; m_hasFit = false; m_fitError.clear(); m_threadLabel.clear(); }

QString StudBoltTool::liveMetricText() const
{
    if (!m_state || !m_state->hasRawMesh()) return QStringLiteral("No scan loaded");
    if (m_hasFit) {
        const QString tag = m_threadLabel.isEmpty() ? QStringLiteral("Stud") : m_threadLabel;
        return QStringLiteral("%1 (%2%3 mm) | Base: (%4, %5, %6) | RMS: %7 mm")
            .arg(tag).arg(QChar(0x00D8)).arg(m_shaftRadiusMm * 2.0, 0, 'f', 1)
            .arg(m_baseWorld.x(), 0, 'f', 1).arg(m_baseWorld.y(), 0, 'f', 1).arg(m_baseWorld.z(), 0, 'f', 1).arg(m_rmsMm, 0, 'f', 2);
    }
    return !m_fitError.isEmpty() ? QStringLiteral("Extraction failed: %1").arg(m_fitError) : QStringLiteral("1-click on bolt/stud shaft to extract base + axis");
}

DiagnosticSeverity StudBoltTool::liveMetricSeverity() const { return !m_fitError.isEmpty() ? DiagnosticSeverity::Error : DiagnosticSeverity::Info; }

} // namespace TubeCAD::App
