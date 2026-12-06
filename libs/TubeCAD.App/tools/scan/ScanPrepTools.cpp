// libs/TubeCAD.App/tools/scan/ScanPrepTools.cpp
// Interactive Caliper, Crop Box, and Clean Islands tools (ZERO VTK / ZERO QtWidgets).

#include "ScanPrepTools.h"

#include <TubeCAD/Scan/ScanPrepOps.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace TubeCAD::App {

namespace {

class UpdateScanCropCommand : public QUndoCommand {
public:
    UpdateScanCropCommand(
        std::weak_ptr<ScanSessionState> state, std::weak_ptr<const Scan::ImmutableRawMesh> raw,
        bool oldActive, const Scan::BoundingBox3f& oldBox,
        bool newActive, const Scan::BoundingBox3f& newBox, const QString& text)
        : QUndoCommand(text), m_state(std::move(state)), m_expectedRaw(std::move(raw))
        , m_oldActive(oldActive), m_oldBox(oldBox), m_newActive(newActive), m_newBox(newBox) {}

    void redo() override { apply(m_newActive, m_newBox); }
    void undo() override { apply(m_oldActive, m_oldBox); }

private:
    void apply(bool active, const Scan::BoundingBox3f& box)
    {
        auto s = m_state.lock();
        auto raw = m_expectedRaw.lock();
        if (!s || !raw || s->rawMesh != raw) return;
        s->cropActive = active;
        s->cropBox = box;
        s->notifyDisplayChanged();
    }

    std::weak_ptr<ScanSessionState> m_state;
    std::weak_ptr<const Scan::ImmutableRawMesh> m_expectedRaw;
    bool m_oldActive = false;
    Scan::BoundingBox3f m_oldBox;
    bool m_newActive = false;
    Scan::BoundingBox3f m_newBox;
};

class UpdateScanIslandsCommand : public QUndoCommand {
public:
    UpdateScanIslandsCommand(
        std::weak_ptr<ScanSessionState> state, std::weak_ptr<const Scan::ImmutableRawMesh> raw,
        std::vector<uint8_t> oldFlags, std::uint64_t oldIslands, std::uint64_t oldTris,
        std::vector<uint8_t> newFlags, std::uint64_t newIslands, std::uint64_t newTris,
        const QString& text)
        : QUndoCommand(text), m_state(std::move(state)), m_expectedRaw(std::move(raw))
        , m_oldFlags(std::move(oldFlags)), m_oldIslands(oldIslands), m_oldTris(oldTris)
        , m_newFlags(std::move(newFlags)), m_newIslands(newIslands), m_newTris(newTris) {}

    void redo() override { apply(m_newFlags, m_newIslands, m_newTris); }
    void undo() override { apply(m_oldFlags, m_oldIslands, m_oldTris); }

private:
    void apply(const std::vector<uint8_t>& flags, std::uint64_t islands, std::uint64_t tris)
    {
        auto s = m_state.lock();
        auto raw = m_expectedRaw.lock();
        if (!s || !raw || s->rawMesh != raw) return;
        s->hiddenTriangleFlags = flags;
        s->hiddenIslandCount = islands;
        s->hiddenTriangleCount = tris;
        s->notifyDisplayChanged();
    }

    std::weak_ptr<ScanSessionState> m_state;
    std::weak_ptr<const Scan::ImmutableRawMesh> m_expectedRaw;
    std::vector<uint8_t> m_oldFlags;
    std::uint64_t m_oldIslands = 0, m_oldTris = 0;
    std::vector<uint8_t> m_newFlags;
    std::uint64_t m_newIslands = 0, m_newTris = 0;
};

} // namespace

std::unique_ptr<QUndoCommand> makeClearScanCropCommand(std::shared_ptr<ScanSessionState> state)
{
    if (!state || !state->hasRawMesh()) return nullptr;
    return std::make_unique<UpdateScanCropCommand>(
        state, state->rawMesh, state->cropActive, state->cropBox,
        false, state->rawMesh->bounds(), QStringLiteral("Clear Scan Crop Box"));
}

// === 1. CaliperScaleTool (scan.caliper) ===

CaliperScaleTool::CaliperScaleTool(std::shared_ptr<ScanSessionState> state)
    : m_state(std::move(state))
{
    seedFromBounds();
}

void CaliperScaleTool::seedFromBounds()
{
    if (!m_state || !m_state->hasRawMesh()) return;
    const auto& b = m_state->rawMesh->bounds();
    const double mx = 0.5 * (double(b.min[0]) + double(b.max[0]));
    const double my = 0.5 * (double(b.min[1]) + double(b.max[1]));
    const double mz = 0.5 * (double(b.min[2]) + double(b.max[2]));
    if (b.extentX() > 1e-4f) { m_pointA = {double(b.min[0]), my, mz}; m_pointB = {double(b.max[0]), my, mz}; }
    else if (b.extentY() > 1e-4f) { m_pointA = {mx, double(b.min[1]), mz}; m_pointB = {mx, double(b.max[1]), mz}; }
    else { m_pointA = {mx, my, double(b.min[2])}; m_pointB = {mx, my, double(b.max[2])}; }
}

CommandDescriptor CaliperScaleTool::descriptor() const
{
    return {QStringLiteral("scan.caliper"), QStringLiteral("2-Pt Caliper"), WorkflowTab::ScanPrep,
            QStringLiteral("Prepare"), QStringLiteral("measure"), QString(),
            QStringLiteral("Calibrate STL scale from 2 reference points"), false};
}

PropertySchema CaliperScaleTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(PickSlotField{QStringLiteral("points"), QStringLiteral("Pick 2 Points"), kScanMeshSelectionMask, 0, 2, false});
    schema.addField(NumericExprField{QStringLiteral("realDist"), QStringLiteral("Real Distance"), QStringLiteral("mm"), 0.001, 1e7, 1.0, m_realDistMm});
    schema.addField(CheckboxField{QStringLiteral("reset"), QStringLiteral("Reset Scale to 1.0"), m_resetScale});
    schema.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Caliper"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void CaliperScaleTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_pickedCount = 0;
    seedFromBounds();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("2-Pt Caliper: click 2 points on STL or enter Real Distance (mm)"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void CaliperScaleTool::onEntityPicked(const PickHit& hit)
{
    const Eigen::Vector3d worldPt(hit.worldX, hit.worldY, hit.worldZ);
    const Eigen::Vector3d rawPt = (m_state && m_state->hasRawMesh()) ? m_state->transform.worldToRaw(worldPt) : worldPt;
    if (m_pickedCount == 0 || m_pickedCount >= 2) { m_pointA = rawPt; m_pickedCount = 1; }
    else { m_pointB = rawPt; m_pickedCount = 2; }
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(m_pickedCount == 1
            ? QStringLiteral("2-Pt Caliper: point 1 picked — click second point on STL")
            : QStringLiteral("2-Pt Caliper: 2 points picked — enter Real Distance and click OK"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void CaliperScaleTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("realDist")) m_realDistMm = parseScanNumericProperty(value, QStringLiteral("mm"), m_realDistValid);
    else if (key == QLatin1String("reset")) { if (const auto* b = std::get_if<bool>(&value)) m_resetScale = *b; }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary CaliperScaleTool::validate() const
{
    if (!m_state || !m_state->hasRawMesh()) {
        return ValidationSummary::error(QStringLiteral("NO_SCAN"), QStringLiteral("Import an STL scan before running 2-Pt Caliper."));
    }
    if (m_resetScale) return ValidationSummary::ok();
    if (m_pickedCount == 1) {
        return ValidationSummary::error(QStringLiteral("NEED_SECOND_POINT"), QStringLiteral("Click a second point on the STL mesh to complete the span."));
    }
    if (!m_realDistValid || !std::isfinite(m_realDistMm) || m_realDistMm <= 1e-6) {
        return ValidationSummary::error(QStringLiteral("INVALID_DIST"), QStringLiteral("Real distance must be > 0 mm."));
    }
    const auto res = Scan::computeCaliperScale(m_pointA, m_pointB, m_realDistMm, m_state->transform);
    return res.ok ? ValidationSummary::ok()
                  : ValidationSummary::error(QStringLiteral("CALIPER_ERROR"), QString::fromStdString(res.errorMessage));
}

bool CaliperScaleTool::isReadyToPreview() const { const auto s = validate(); return s.valid && !s.hasErrors(); }

std::unique_ptr<QUndoCommand> CaliperScaleTool::commit()
{
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_state || !m_state->hasRawMesh()) return nullptr;
    Scan::ScanTransform nextXf = m_state->transform;
    if (m_resetScale) {
        if (m_state->transform.scale > 1e-12) {
            nextXf.alignmentMatrix.block<3, 1>(0, 3) *= (1.0 / m_state->transform.scale);
        }
        nextXf.scale = 1.0;
    } else {
        const auto res = Scan::computeCaliperScale(m_pointA, m_pointB, m_realDistMm, m_state->transform);
        if (!res.ok) return nullptr;
        nextXf = res.updatedTransform;
    }
    return std::make_unique<UpdateScanTransformCommand>(
        m_state, m_state->rawMesh, m_state->transform, nextXf, QStringLiteral("2-Pt Caliper Scale"));
}

void CaliperScaleTool::onCancel() { m_pickedCount = 0; }

QString CaliperScaleTool::liveMetricText() const
{
    if (!m_state || !m_state->hasRawMesh()) return QStringLiteral("No scan loaded");
    if (m_resetScale) return QStringLiteral("Reset scale -> 1.0000x (current: %1x)").arg(m_state->transform.scale, 0, 'f', 4);
    if (m_pickedCount == 1) return QStringLiteral("1/2 points picked — pick point 2");
    const auto res = Scan::computeCaliperScale(m_pointA, m_pointB, m_realDistMm, m_state->transform);
    if (!res.ok) return QString::fromStdString(res.errorMessage);
    return QStringLiteral("Raw %1: %2 mm -> Scale %3x")
        .arg(m_pickedCount == 2 ? QStringLiteral("picked") : QStringLiteral("span"))
        .arg(res.rawDistanceMm, 0, 'f', 2).arg(res.scaleFactor, 0, 'f', 4);
}

DiagnosticSeverity CaliperScaleTool::liveMetricSeverity() const
{
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

// === 2. CropBoxTool (scan.crop_box) ===

CropBoxTool::CropBoxTool(std::shared_ptr<ScanSessionState> state)
    : m_state(std::move(state))
{
    seedFromState();
}

void CropBoxTool::seedFromState()
{
    if (!m_state || !m_state->hasRawMesh()) return;
    const Scan::BoundingBox3f worldBox = (m_state->cropActive && m_state->cropBox.valid)
        ? transformBoundsToWorld(m_state->cropBox, m_state->transform)
        : makeInsetCropBox(transformBoundsToWorld(m_state->rawMesh->bounds(), m_state->transform));
    if (!worldBox.valid) return;
    for (int i = 0; i < 3; ++i) {
        const double rMin = roundScanCoord2(double(worldBox.min[i]));
        const double rMax = roundScanCoord2(double(worldBox.max[i]));
        m_min[i] = (rMax > rMin) ? rMin : double(worldBox.min[i]);
        m_max[i] = (rMax > rMin) ? rMax : double(worldBox.max[i]);
        m_validMin[i] = m_validMax[i] = true;
    }
}

CommandDescriptor CropBoxTool::descriptor() const
{
    return {QStringLiteral("scan.crop_box"), QStringLiteral("Crop Box"), WorkflowTab::ScanPrep,
            QStringLiteral("Prepare"), QStringLiteral("crop_box"), QString(),
            QStringLiteral("Restrict active scan workzone to 3D bounding box"), false};
}

PropertySchema CropBoxTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(CheckboxField{QStringLiteral("enabled"), QStringLiteral("Enable Crop Box"), m_enabled});
    schema.addField(NumericExprField{QStringLiteral("minX"), QStringLiteral("Min X"), QStringLiteral("mm"), -1e7, 1e7, 5.0, m_min[0]});
    schema.addField(NumericExprField{QStringLiteral("maxX"), QStringLiteral("Max X"), QStringLiteral("mm"), -1e7, 1e7, 5.0, m_max[0]});
    schema.addField(NumericExprField{QStringLiteral("minY"), QStringLiteral("Min Y"), QStringLiteral("mm"), -1e7, 1e7, 5.0, m_min[1]});
    schema.addField(NumericExprField{QStringLiteral("maxY"), QStringLiteral("Max Y"), QStringLiteral("mm"), -1e7, 1e7, 5.0, m_max[1]});
    schema.addField(NumericExprField{QStringLiteral("minZ"), QStringLiteral("Min Z"), QStringLiteral("mm"), -1e7, 1e7, 5.0, m_min[2]});
    schema.addField(NumericExprField{QStringLiteral("maxZ"), QStringLiteral("Max Z"), QStringLiteral("mm"), -1e7, 1e7, 5.0, m_max[2]});
    schema.addField(CheckboxField{QStringLiteral("resetFull"), QStringLiteral("Reset to Full Bounds"), m_resetFull});
    schema.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Workzone"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void CropBoxTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_enabled = true;
    m_resetFull = false;
    seedFromState();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Crop Box: adjust XYZ workzone bounds and click OK"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void CropBoxTool::onEntityPicked(const PickHit&) {}

void CropBoxTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("enabled")) { if (const auto* b = std::get_if<bool>(&value)) m_enabled = *b; }
    else if (key == QLatin1String("resetFull")) { if (const auto* b = std::get_if<bool>(&value)) m_resetFull = *b; }
    else if (key == QLatin1String("minX")) m_min[0] = parseScanNumericProperty(value, QStringLiteral("mm"), m_validMin[0]);
    else if (key == QLatin1String("maxX")) m_max[0] = parseScanNumericProperty(value, QStringLiteral("mm"), m_validMax[0]);
    else if (key == QLatin1String("minY")) m_min[1] = parseScanNumericProperty(value, QStringLiteral("mm"), m_validMin[1]);
    else if (key == QLatin1String("maxY")) m_max[1] = parseScanNumericProperty(value, QStringLiteral("mm"), m_validMax[1]);
    else if (key == QLatin1String("minZ")) m_min[2] = parseScanNumericProperty(value, QStringLiteral("mm"), m_validMin[2]);
    else if (key == QLatin1String("maxZ")) m_max[2] = parseScanNumericProperty(value, QStringLiteral("mm"), m_validMax[2]);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary CropBoxTool::validate() const
{
    if (!m_state || !m_state->hasRawMesh()) {
        return ValidationSummary::error(QStringLiteral("NO_SCAN"), QStringLiteral("Import an STL scan before configuring Crop Box."));
    }
    if (m_resetFull || !m_enabled) return ValidationSummary::ok();
    for (int i = 0; i < 3; ++i) {
        if (!m_validMin[i] || !m_validMax[i] || !std::isfinite(m_min[i]) || !std::isfinite(m_max[i])) {
            return ValidationSummary::error(QStringLiteral("INVALID_CROP_BOUNDS"), QStringLiteral("All crop limits must be finite."));
        }
        if (m_min[i] >= m_max[i]) {
            return ValidationSummary::error(QStringLiteral("INVALID_CROP_BOUNDS"), QStringLiteral("Crop Min must be strictly less than Crop Max."));
        }
    }
    return ValidationSummary::ok();
}

bool CropBoxTool::isReadyToPreview() const { const auto s = validate(); return s.valid && !s.hasErrors(); }

std::unique_ptr<QUndoCommand> CropBoxTool::commit()
{
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_state || !m_state->hasRawMesh()) return nullptr;
    const bool nextActive = m_enabled && !m_resetFull;
    Scan::BoundingBox3f nextBox = m_state->rawMesh->bounds();
    if (nextActive) {
        nextBox = transformWorldBoundsToRaw(m_min, m_max, m_state->transform);
        if (!nextBox.valid) return nullptr;
    }
    return std::make_unique<UpdateScanCropCommand>(
        m_state, m_state->rawMesh, m_state->cropActive, m_state->cropBox,
        nextActive, nextBox, QStringLiteral("Scan Crop Box"));
}

void CropBoxTool::onCancel() {}

QString CropBoxTool::liveMetricText() const
{
    if (!m_state || !m_state->hasRawMesh()) return QStringLiteral("No scan loaded");
    if (m_resetFull || !m_enabled) return QStringLiteral("Full scan bounds (crop disabled)");
    return QStringLiteral("%1 x %2 x %3 mm")
        .arg(m_max[0] - m_min[0], 0, 'f', 1).arg(m_max[1] - m_min[1], 0, 'f', 1).arg(m_max[2] - m_min[2], 0, 'f', 1);
}

DiagnosticSeverity CropBoxTool::liveMetricSeverity() const
{
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

// === 3. CleanIslandsTool (scan.clean_islands) ===

CleanIslandsTool::CleanIslandsTool(std::shared_ptr<ScanSessionState> state)
    : m_state(std::move(state)) {}

CommandDescriptor CleanIslandsTool::descriptor() const
{
    return {QStringLiteral("scan.clean_islands"), QStringLiteral("Clean Islands"), WorkflowTab::ScanPrep,
            QStringLiteral("Prepare"), QStringLiteral("live_slice"), QString(),
            QStringLiteral("Hide small detached floating scan noise islands"), false};
}

PropertySchema CleanIslandsTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(NumericExprField{QStringLiteral("minRatioPct"), QStringLiteral("Min Island %"), QString(), 0.0, 50.0, 0.1, m_minRatioPct});
    schema.addField(NumericExprField{QStringLiteral("minTris"), QStringLiteral("Min Triangles"), QString(), 1.0, 1000000.0, 50.0, m_minTris});
    schema.addField(CheckboxField{QStringLiteral("restoreAll"), QStringLiteral("Restore Hidden Islands"), m_restoreAll});
    schema.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Islands"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void CleanIslandsTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Clean Islands: configure minimum size threshold and click OK"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void CleanIslandsTool::onEntityPicked(const PickHit&) {}

void CleanIslandsTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("minRatioPct")) m_minRatioPct = parseScanNumericProperty(value, QString(), m_minRatioValid);
    else if (key == QLatin1String("minTris")) m_minTris = parseScanNumericProperty(value, QString(), m_minTrisValid);
    else if (key == QLatin1String("restoreAll")) { if (const auto* b = std::get_if<bool>(&value)) m_restoreAll = *b; }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary CleanIslandsTool::validate() const
{
    if (!m_state || !m_state->hasRawMesh()) {
        return ValidationSummary::error(QStringLiteral("NO_SCAN"), QStringLiteral("Import an STL scan before running Clean Islands."));
    }
    if (m_restoreAll) return ValidationSummary::ok();
    if (!m_minRatioValid || !std::isfinite(m_minRatioPct) || m_minRatioPct < 0.0 || m_minRatioPct > 50.0) {
        return ValidationSummary::error(QStringLiteral("INVALID_RATIO"), QStringLiteral("Min Island % must be between 0 and 50."));
    }
    if (!m_minTrisValid || !std::isfinite(m_minTris) || m_minTris < 1.0) {
        return ValidationSummary::error(QStringLiteral("INVALID_TRIS"), QStringLiteral("Min Triangles must be >= 1."));
    }
    return ValidationSummary::ok();
}

bool CleanIslandsTool::isReadyToPreview() const { const auto s = validate(); return s.valid && !s.hasErrors(); }

std::unique_ptr<QUndoCommand> CleanIslandsTool::commit()
{
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_state || !m_state->hasRawMesh()) return nullptr;
    if (m_restoreAll) {
        return std::make_unique<UpdateScanIslandsCommand>(
            m_state, m_state->rawMesh,
            m_state->hiddenTriangleFlags, m_state->hiddenIslandCount, m_state->hiddenTriangleCount,
            std::vector<uint8_t>{}, 0ULL, 0ULL, QStringLiteral("Restore Scan Islands"));
    }
    const auto res = Scan::detectIslands(
        *m_state->rawMesh, m_minRatioPct / 100.0, static_cast<uint64_t>(std::llround(m_minTris)));
    if (!res.ok) {
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("ISLANDS_ERROR"), QString::fromStdString(res.errorMessage)));
        }
        return nullptr;
    }
    return std::make_unique<UpdateScanIslandsCommand>(
        m_state, m_state->rawMesh,
        m_state->hiddenTriangleFlags, m_state->hiddenIslandCount, m_state->hiddenTriangleCount,
        res.hiddenTriangleFlags, res.hiddenIslandCount, res.hiddenTriangleCount,
        QStringLiteral("Clean Scan Islands"));
}

void CleanIslandsTool::onCancel() {}

QString CleanIslandsTool::liveMetricText() const
{
    if (!m_state || !m_state->hasRawMesh()) return QStringLiteral("No scan loaded");
    if (m_restoreAll) return QStringLiteral("Restore all hidden triangles (%L1 currently hidden)").arg(m_state->hiddenTriangleCount);
    return QStringLiteral("Hidden: %L1 islands (%L2 tris) | Cut < %3% or < %L4 tris")
        .arg(m_state->hiddenIslandCount).arg(m_state->hiddenTriangleCount)
        .arg(m_minRatioPct, 0, 'f', 2).arg(static_cast<qint64>(std::llround(m_minTris)));
}

DiagnosticSeverity CleanIslandsTool::liveMetricSeverity() const
{
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

} // namespace TubeCAD::App
