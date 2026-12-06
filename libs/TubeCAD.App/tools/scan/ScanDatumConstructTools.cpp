// libs/TubeCAD.App/tools/scan/ScanDatumConstructTools.cpp
// Layer-4 SphereTarget, ConstructPlane & LiveSection tools + shared plane/slice helpers (ZERO VTK / ZERO QtWidgets).

#include "ScanDatumTools.h"

#include <TubeCAD/Scan/LiveSectionSlicer.h>
#include <TubeCAD/Scan/ScanPrimitiveFitter.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <utility>

namespace TubeCAD::App {

namespace {

constexpr double kPi = 3.14159265358979323846;

double safeScale(const ScanSessionState& s) noexcept
{
    return (s.transform.isValid() && s.transform.scale > 1e-12) ? s.transform.scale : 1.0;
}

class AddDatumPlaneCommand : public QUndoCommand {
public:
    AddDatumPlaneCommand(std::weak_ptr<ScanSessionState> state, QString name,
                         const Geometry::Plane& plane, bool updateLastFitted)
        : QUndoCommand(QStringLiteral("Add %1").arg(name))
        , m_state(std::move(state)), m_name(std::move(name)), m_plane(plane), m_updateLastFitted(updateLastFitted) {}

    void redo() override
    {
        auto s = m_state.lock();
        if (!s) return;
        if (!m_capturedPrev) { m_prevLastFitted = s->lastFittedPlane; m_capturedPrev = true; }
        if (s->partDocument) {
            m_planeId = (m_planeId <= 0)
                ? s->partDocument->addReferencePlane(m_name, m_plane)
                : s->partDocument->addReferencePlaneWithId(m_planeId, m_name, m_plane, true);
        }
        if (m_updateLastFitted) s->lastFittedPlane = m_plane;
        if (s->onReferencePlaneCreated) s->onReferencePlaneCreated(m_name, m_plane);
        else if (s->onReferencePlanesChanged) s->onReferencePlanesChanged();
    }

    void undo() override
    {
        auto s = m_state.lock();
        if (!s) return;
        if (s->partDocument && m_planeId > 0) s->partDocument->removeReferencePlane(m_planeId);
        if (m_updateLastFitted) s->lastFittedPlane = m_prevLastFitted;
        if (s->onReferencePlanesChanged) s->onReferencePlanesChanged();
    }

private:
    std::weak_ptr<ScanSessionState> m_state;
    QString m_name;
    Geometry::Plane m_plane;
    bool m_updateLastFitted = false, m_capturedPrev = false;
    std::optional<Geometry::Plane> m_prevLastFitted;
    int m_planeId = -1;
};

class UpdateLiveSectionCommand : public QUndoCommand {
public:
    UpdateLiveSectionCommand(std::weak_ptr<ScanSessionState> state, LiveSectionState oldState, LiveSectionState newState)
        : QUndoCommand(QStringLiteral("Live Section"))
        , m_state(std::move(state)), m_oldState(std::move(oldState)), m_newState(std::move(newState))
    {
        if (auto s = m_state.lock()) m_expectedRaw = s->rawMesh;
    }

    void redo() override { apply(m_newState); }
    void undo() override { apply(m_oldState); }

private:
    void apply(const LiveSectionState& ls)
    {
        auto s = m_state.lock();
        auto raw = m_expectedRaw.lock();
        if (!s || !raw || s->rawMesh != raw) return;
        s->liveSection = ls;
        s->notifyLiveSectionChanged();
    }
    std::weak_ptr<ScanSessionState> m_state;
    std::weak_ptr<const Scan::ImmutableRawMesh> m_expectedRaw;
    LiveSectionState m_oldState, m_newState;
};

Eigen::Vector3d planeWorldCenter(const ScanSessionState* state) noexcept
{
    if (!state || !state->hasRawMesh()) return Eigen::Vector3d::Zero();
    const Scan::BoundingBox3f wb = transformBoundsToWorld(state->rawMesh->bounds(), state->transform);
    if (!wb.valid) return Eigen::Vector3d::Zero();
    return {0.5 * (double(wb.min[0]) + double(wb.max[0])),
            0.5 * (double(wb.min[1]) + double(wb.max[1])),
            0.5 * (double(wb.min[2]) + double(wb.max[2]))};
}

} // namespace

QString nextUniqueDatumPlaneName(const Model::PartDocument* doc, const QString& prefix)
{
    for (int idx = 1; idx < 10000; ++idx) {
        const QString candidate = QStringLiteral("%1 %2").arg(prefix).arg(idx);
        if (!doc || !doc->referencePlaneByName(candidate)) return candidate;
    }
    return prefix;
}

std::unique_ptr<QUndoCommand> makeAddDatumPlaneCommand(std::weak_ptr<ScanSessionState> state,
                                                       QString name, const Geometry::Plane& plane, bool updateLastFitted)
{
    return std::make_unique<AddDatumPlaneCommand>(std::move(state), std::move(name), plane, updateLastFitted);
}

bool sliceScanSessionWithPlane(ScanSessionState& state, const Eigen::Vector3d& planeOriginWorld,
                               const Eigen::Vector3d& planeNormalWorld, bool autoClip)
{
    if (!planeOriginWorld.allFinite() || !planeNormalWorld.allFinite() || planeNormalWorld.squaredNorm() <= 1e-12) return false;
    const Eigen::Vector3d nW = planeNormalWorld.normalized();
    state.liveSection.active = true;
    state.liveSection.autoClip = autoClip;
    state.liveSection.planeOriginWorld = planeOriginWorld;
    state.liveSection.planeNormalWorld = nW;
    state.liveSection.polylinesWorld.clear();
    state.liveSection.segmentCount = 0;
    state.liveSection.sliceTimeMs = 0.0;

    if (state.hasRawMesh() && state.bvh && !state.bvh->empty()) {
        const Eigen::Vector3d rawOrig = state.transform.worldToRaw(planeOriginWorld);
        Eigen::Vector3d rawN = state.transform.alignmentMatrix.block<3, 3>(0, 0).transpose() * nW;
        rawN = (rawN.allFinite() && rawN.squaredNorm() > 1e-24) ? rawN.normalized() : nW;
        Scan::QueryFilter filter;
        if (state.cropActive && state.cropBox.valid) filter.cropBox = &state.cropBox;
        if (!state.hiddenTriangleFlags.empty()) filter.hiddenFlags = &state.hiddenTriangleFlags;

        const auto res = Scan::sliceMeshWithPlane(*state.rawMesh, *state.bvh, rawOrig, rawN, &filter);
        state.liveSection.polylinesWorld.reserve(res.polylines.size());
        for (const auto& pl : res.polylines) {
            if (pl.points3D.size() < 2ULL) continue;
            std::vector<Eigen::Vector3d> ptsW;
            ptsW.reserve(pl.points3D.size() + (pl.closed ? 1ULL : 0ULL));
            for (const auto& p : pl.points3D) ptsW.push_back(state.transform.rawToWorld(p));
            if (pl.closed && ptsW.size() >= 3ULL) ptsW.push_back(ptsW.front());
            state.liveSection.polylinesWorld.push_back(std::move(ptsW));
        }
        state.liveSection.segmentCount = res.rawSegmentCount;
        state.liveSection.sliceTimeMs = res.buildTimeMs;
    }
    state.notifyLiveSectionChanged();
    return true;
}

// === 4. SphereTargetTool (datum.sphere_target) ===

SphereTargetTool::SphereTargetTool(std::shared_ptr<ScanSessionState> state) : ScanDatumToolBase(std::move(state)) {}

CommandDescriptor SphereTargetTool::descriptor() const
{
    return {QStringLiteral("datum.sphere_target"), QStringLiteral("Sphere Target"), WorkflowTab::DatumSTL,
            QStringLiteral("Fit (STL)"), QStringLiteral("revolve"), QString(),
            QStringLiteral("Fit calibration target sphere center and diameter from STL scan"), false};
}

PropertySchema SphereTargetTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(PickSlotField{QStringLiteral("pick_sphere"), QStringLiteral("Click Sphere"), kScanMeshSelectionMask, 0, 5, false});
    schema.addField(NumericExprField{QStringLiteral("search_r"), QStringLiteral("Search Radius"), QStringLiteral("mm"), 5.0, 150.0, 5.0, m_searchRadiusMm});
    schema.addField(LiveMetricBanner{QStringLiteral("sphere_status"), QStringLiteral("Sphere"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void SphereTargetTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; onCancel();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Sphere Target: click a calibration sphere on the STL scan"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SphereTargetTool::onEntityPicked(const PickHit& hit)
{
    if (!m_state || !m_state->hasRawMesh()) return;
    const Eigen::Vector3d worldPt(hit.worldX, hit.worldY, hit.worldZ);
    if (!worldPt.allFinite()) return;
    if (m_seedRawPts.size() >= 5ULL) m_seedRawPts.clear();
    m_seedRawPts.push_back(m_state->transform.worldToRaw(worldPt));
    recomputeFit();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SphereTargetTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("search_r")) {
        m_searchRadiusMm = parseScanNumericProperty(value, QStringLiteral("mm"), m_radiusValid);
        if (m_radiusValid) m_searchRadiusMm = std::clamp(m_searchRadiusMm, 5.0, 150.0);
        recomputeFit();
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SphereTargetTool::recomputeFit()
{
    m_hasFit = false; m_fitError.clear();
    if (!m_state || !m_state->hasRawMesh() || !m_state->bvh || m_state->bvh->empty() || m_seedRawPts.empty()) return;
    const double scale = safeScale(*m_state);
    const auto tris = collectScanBrushTriangles(*m_state, m_seedRawPts, m_searchRadiusMm / scale, 85.0, 6ULL, 60000ULL);
    if (tris.size() < 4ULL) { m_fitError = QStringLiteral("INSUFFICIENT_MESH"); return; }

    std::vector<Eigen::Vector3d> pts;
    Scan::collectUniqueVerticesFromTriangles(*m_state->rawMesh, tris, pts, nullptr);
    Scan::SphereFitOptions opts;
    opts.minSigmaMm = 0.02 / scale; opts.minRadiusMm = 0.1 / scale; opts.maxRadiusMm = 10000.0 / scale;

    const auto res = Scan::fitSphereIrls(pts, opts);
    if (!res.valid) { m_fitError = QString::fromStdString(res.errorCode); return; }
    m_centerWorld = m_state->transform.rawToWorld(res.center);
    m_radiusMm = res.radiusMm * scale; m_rmsMm = res.rmsErrorMm * scale;
    m_hasFit = true;
}

ValidationSummary SphereTargetTool::validate() const
{
    if (!m_state || !m_state->hasRawMesh()) return ValidationSummary::error(QStringLiteral("NO_SCAN"), QStringLiteral("Import an STL scan before fitting a sphere target."));
    if (!m_radiusValid) return ValidationSummary::error(QStringLiteral("INVALID_PARAM"), QStringLiteral("Search radius must be valid."));
    if (!m_hasFit) {
        return !m_fitError.isEmpty()
            ? ValidationSummary::error(m_fitError, QStringLiteral("Sphere fit failed (%1).").arg(m_fitError))
            : ValidationSummary::error(QStringLiteral("NEED_SPHERE_PICK"), QStringLiteral("Click a calibration sphere on the scan."));
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> SphereTargetTool::commit()
{
    if (!isReadyToPreview() || !m_state) return nullptr;
    const QString name = QStringLiteral("Sphere Target (%1%2)").arg(QChar(0x00D8)).arg(m_radiusMm * 2.0, 0, 'f', 1);
    return makeAddDatumAxisCommand(m_state, name, m_centerWorld, Eigen::Vector3d::UnitZ(), m_radiusMm, QStringLiteral("sphere"));
}

void SphereTargetTool::onCancel() { m_seedRawPts.clear(); m_hasFit = false; m_fitError.clear(); }

QString SphereTargetTool::liveMetricText() const
{
    if (!m_state || !m_state->hasRawMesh()) return QStringLiteral("No scan loaded");
    if (m_hasFit) {
        return QStringLiteral("%1%2 mm | Center: (%3, %4, %5) | RMS: %6 mm")
            .arg(QChar(0x00D8)).arg(m_radiusMm * 2.0, 0, 'f', 1)
            .arg(m_centerWorld.x(), 0, 'f', 1).arg(m_centerWorld.y(), 0, 'f', 1).arg(m_centerWorld.z(), 0, 'f', 1).arg(m_rmsMm, 0, 'f', 2);
    }
    return !m_fitError.isEmpty() ? QStringLiteral("Fit failed: %1").arg(m_fitError) : QStringLiteral("Click a calibration sphere on the scan");
}

DiagnosticSeverity SphereTargetTool::liveMetricSeverity() const { return !m_fitError.isEmpty() ? DiagnosticSeverity::Error : DiagnosticSeverity::Info; }

// === 6. LiveSectionTool (datum.live_slice) ===

LiveSectionTool::LiveSectionTool(std::shared_ptr<ScanSessionState> state) : ScanDatumToolBase(std::move(state))
{
    seedFromBounds(true);
}

void LiveSectionTool::seedFromBounds(bool resetOffset)
{
    m_sliderMin = -300.0; m_sliderMax = 300.0;
    if (resetOffset) { m_offsetMm = 0.0; m_offsetValid = true; }
    if (!m_state || !m_state->hasRawMesh()) return;
    const Scan::BoundingBox3f wb = transformBoundsToWorld(m_state->rawMesh->bounds(), m_state->transform);
    if (!wb.valid) return;
    const int coord = (m_axisIndex == 0) ? 2 : (m_axisIndex == 1 ? 1 : 0);
    m_sliderMin = std::min(-300.0, std::floor(double(wb.min[coord]) - 20.0));
    m_sliderMax = std::max(300.0, std::ceil(double(wb.max[coord]) + 20.0));
    if (resetOffset) {
        m_offsetMm = roundScanCoord2(0.5 * (double(wb.min[coord]) + double(wb.max[coord])));
        m_offsetValid = true;
    }
}

CommandDescriptor LiveSectionTool::descriptor() const
{
    return {QStringLiteral("datum.live_slice"), QStringLiteral("Live Section"), WorkflowTab::DatumSTL,
            QStringLiteral("Construct"), QStringLiteral("live_slice"), QString(),
            QStringLiteral("Slice STL scan with live plane contour and hardware Auto-Clip"), false};
}

PropertySchema LiveSectionTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(SegmentedToggleField{QStringLiteral("axis"), QStringLiteral("Slice Plane"),
        {QStringLiteral("XY (Z)"), QStringLiteral("XZ (Y)"), QStringLiteral("YZ (X)")}, m_axisIndex});
    schema.addField(NumericExprField{QStringLiteral("offset"), QStringLiteral("Offset"), QStringLiteral("mm"), -5000.0, 5000.0, 5.0, m_offsetMm});
    schema.addField(SliderField{QStringLiteral("offset_slider"), QStringLiteral("Slide"), m_sliderMin, m_sliderMax, m_offsetMm});
    schema.addField(CheckboxField{QStringLiteral("auto_clip"), QStringLiteral("Auto-Clip Foreground STL"), m_autoClip});
    schema.addField(CheckboxField{QStringLiteral("keep_active"), QStringLiteral("Keep Slice Active"), m_keepActive});
    schema.addField(LiveMetricBanner{QStringLiteral("slice_status"), QStringLiteral("Live Slice"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void LiveSectionTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; m_syncKey.clear();
    if (m_state) { m_savedState = m_state->liveSection; m_hasSavedState = true; }
    updateLiveSlice();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Live Section: slide plane offset or toggle Auto-Clip, then click OK"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void LiveSectionTool::onEntityPicked(const PickHit&) {}

void LiveSectionTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    m_syncKey.clear();
    if (key == QLatin1String("axis")) {
        if (const auto* i = std::get_if<int>(&value)) m_axisIndex = std::clamp(*i, 0, 2);
        seedFromBounds(true); m_syncKey = QStringLiteral("both");
    } else if (key == QLatin1String("offset")) {
        m_offsetMm = parseScanNumericProperty(value, QStringLiteral("mm"), m_offsetValid);
        if (m_offsetValid) m_offsetMm = std::clamp(m_offsetMm, -5000.0, 5000.0);
        m_syncKey = QStringLiteral("offset_slider");
    } else if (key == QLatin1String("offset_slider")) {
        m_offsetMm = parseScanNumericProperty(value, QStringLiteral("mm"), m_offsetValid);
        m_syncKey = QStringLiteral("offset");
    } else if (key == QLatin1String("auto_clip")) {
        if (const auto* b = std::get_if<bool>(&value)) m_autoClip = *b;
    } else if (key == QLatin1String("keep_active")) {
        if (const auto* b = std::get_if<bool>(&value)) m_keepActive = *b;
    }
    updateLiveSlice();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void LiveSectionTool::updateLiveSlice()
{
    if (!m_state || !m_offsetValid || !std::isfinite(m_offsetMm)) return;
    Eigen::Vector3d origin = planeWorldCenter(m_state.get());
    Eigen::Vector3d normal = Eigen::Vector3d::UnitZ();
    if (m_axisIndex == 0) { origin.z() = m_offsetMm; normal = Eigen::Vector3d::UnitZ(); }
    else if (m_axisIndex == 1) { origin.y() = m_offsetMm; normal = Eigen::Vector3d::UnitY(); }
    else { origin.x() = m_offsetMm; normal = Eigen::Vector3d::UnitX(); }
    sliceScanSessionWithPlane(*m_state, origin, normal, m_autoClip);
}

std::vector<std::pair<QString, PropertyValue>> LiveSectionTool::syncedCardProperties() const
{
    if (m_syncKey == QLatin1String("offset")) return {{QStringLiteral("offset"), roundScanCoord2(m_offsetMm)}};
    if (m_syncKey == QLatin1String("offset_slider")) return {{QStringLiteral("offset_slider"), m_offsetMm}};
    if (m_syncKey == QLatin1String("both")) return {{QStringLiteral("offset"), roundScanCoord2(m_offsetMm)}, {QStringLiteral("offset_slider"), m_offsetMm}};
    return {};
}

std::vector<SliderRangeSync> LiveSectionTool::syncedSliderRanges() const
{
    if (m_syncKey == QLatin1String("both")) {
        return {{QStringLiteral("offset_slider"), m_sliderMin, m_sliderMax, m_offsetMm}};
    }
    return {};
}

ValidationSummary LiveSectionTool::validate() const
{
    if (!m_state || !m_state->hasRawMesh()) return ValidationSummary::error(QStringLiteral("NO_SCAN"), QStringLiteral("Import an STL scan before running Live Section."));
    if (!m_offsetValid || !std::isfinite(m_offsetMm)) return ValidationSummary::error(QStringLiteral("INVALID_OFFSET"), QStringLiteral("Slice offset must be finite."));
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> LiveSectionTool::commit()
{
    if (!isReadyToPreview() || !m_state) return nullptr;
    updateLiveSlice();
    LiveSectionState finalState = m_state->liveSection;
    finalState.active = m_keepActive;
    finalState.autoClip = m_keepActive && m_autoClip;
    if (!m_keepActive) { finalState.polylinesWorld.clear(); finalState.segmentCount = 0; }
    m_hasSavedState = false;
    return std::make_unique<UpdateLiveSectionCommand>(m_state, m_savedState, std::move(finalState));
}

void LiveSectionTool::onCancel()
{
    if (m_hasSavedState && m_state) {
        m_state->liveSection = m_savedState;
        m_state->notifyLiveSectionChanged();
    }
    m_hasSavedState = false;
}

QString LiveSectionTool::liveMetricText() const
{
    if (!m_state || !m_state->hasRawMesh()) return QStringLiteral("No scan loaded");
    if (!m_state->bvh || m_state->bvh->empty()) return QStringLiteral("Waiting for Scan BVH...");
    const auto& ls = m_state->liveSection;
    return QStringLiteral("%1 polylines (%2 segs) | %3 ms")
        .arg(static_cast<qulonglong>(ls.polylinesWorld.size()))
        .arg(static_cast<qulonglong>(ls.segmentCount))
        .arg(ls.sliceTimeMs, 0, 'f', 1);
}

DiagnosticSeverity LiveSectionTool::liveMetricSeverity() const
{
    if (!m_state || !m_state->hasRawMesh() || !m_offsetValid) return DiagnosticSeverity::Error;
    return (!m_state->bvh || m_state->bvh->empty()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

} // namespace TubeCAD::App
