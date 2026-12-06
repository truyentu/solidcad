// libs/TubeCAD.App/tools/sheetmetal/SheetFlangeAndBendTools.cpp
#include "SheetFlangeAndBendTools.h"

#include <TubeCAD/SheetMetalCore/SheetMetalCodec.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::App {

namespace {

const QStringList kEdgeChoices = {
    QStringLiteral("Edge 0"), QStringLiteral("Edge 1"),
    QStringLiteral("Edge 2"), QStringLiteral("Edge 3"),
    QStringLiteral("Adjacent Pair (0 + 1 Auto-Miter)"),
    QStringLiteral("All 4 Perimeter Edges")
};
const QStringList kLengthDatums = {
    QStringLiteral("Outer Virtual Sharp"),
    QStringLiteral("Inner Virtual Sharp"),
    QStringLiteral("Tangent Bend")
};
const QStringList kFlangePositions = {
    QStringLiteral("Material Inside"),
    QStringLiteral("Material Outside"),
    QStringLiteral("Bend Outside"),
    QStringLiteral("Bend From Virtual Sharp"),
    QStringLiteral("Tangent To Bend")
};
const QStringList kEndConditions = {
    QStringLiteral("Blind"),
    QStringLiteral("Up to Vertex"),
    QStringLiteral("Up to Edge & Merge"),
    QStringLiteral("Up to STL (+ Weld Gap)")
};
const QStringList kDirections = {QStringLiteral("Up"), QStringLiteral("Down")};
const QStringList kMiterChains = {
    QStringLiteral("2 Adjacent Edges (0, 1)"),
    QStringLiteral("3-Sided U Chain (0, 1, 2)"),
    QStringLiteral("All 4 Perimeter Edges")
};
const QStringList kHemTypes = {
    QStringLiteral("Closed"), QStringLiteral("Open"),
    QStringLiteral("Tear Drop"), QStringLiteral("Rolled")
};
const QStringList kHemPositions = {
    QStringLiteral("Material Inside"), QStringLiteral("Bend Outside")
};
const QStringList kJogDimModes = {
    QStringLiteral("Outside Offset"), QStringLiteral("Inside Offset"), QStringLiteral("Overall Dimension")
};
const QStringList kBendPosModes = {
    QStringLiteral("Bend Centerline"), QStringLiteral("Material Inside"),
    QStringLiteral("Material Outside"), QStringLiteral("Bend Outside")
};

} // namespace

// ============================================================================
// SheetEdgeFlangeTool (INS-SW-10 F01)
// ============================================================================

SheetEdgeFlangeTool::SheetEdgeFlangeTool(std::shared_ptr<SheetToolSession> session)
    : m_session(std::move(session))
{
}

CommandDescriptor SheetEdgeFlangeTool::descriptor() const
{
    return {QStringLiteral("sheet.edge_flange"), QStringLiteral("Edge Flange"),
            WorkflowTab::Solid3D, QStringLiteral("Flanges & Bends"), QStringLiteral("sm_edge_flange"),
            QString(), QStringLiteral("Multi-Edge Flange with Auto-Miter, 5 Positions, 3 Datums & Up-to-STL"), false};
}

PropertySchema SheetEdgeFlangeTool::propertySchema() const
{
    PropertySchema s;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    s.addField(SegmentedToggleField{QStringLiteral("parentFlange"), QStringLiteral("Parent Flange"),
                                    m_session ? m_session->flangeChoiceLabels(part) : QStringList{QStringLiteral("Base Flange #0")},
                                    m_parentFlangeChoice});
    s.addField(SegmentedToggleField{QStringLiteral("edgeSelection"), QStringLiteral("Edges"), kEdgeChoices, m_edgeMode});
    s.addField(NumericExprField{QStringLiteral("angleDeg"), QStringLiteral("Bend Angle"), QStringLiteral("deg"), 1.0, 179.0, 5.0, m_angleDeg});
    s.addField(SegmentedToggleField{QStringLiteral("endCondition"), QStringLiteral("End Condition"), kEndConditions, m_endCondition});
    s.addField(NumericExprField{QStringLiteral("lengthMm"), QStringLiteral("Flange Length"), QStringLiteral("mm"), 2.0, 2000.0, 5.0, m_lengthMm});
    s.addField(NumericExprField{QStringLiteral("weldGapMm"), QStringLiteral("STL Weld Gap"), QStringLiteral("mm"), 0.0, 20.0, 0.25, m_weldGapMm});
    s.addField(SegmentedToggleField{QStringLiteral("lengthDatum"), QStringLiteral("Length Datum"), kLengthDatums, m_lengthDatum});
    s.addField(SegmentedToggleField{QStringLiteral("flangePosition"), QStringLiteral("Flange Position"), kFlangePositions, m_flangePosition});
    s.addField(SegmentedToggleField{QStringLiteral("direction"), QStringLiteral("Bend Direction"), kDirections, m_direction});
    s.addField(CheckboxField{QStringLiteral("autoMiter"), QStringLiteral("Auto-Miter Adjacent Flanges"), m_autoMiter});
    s.addField(NumericExprField{QStringLiteral("miterGapMm"), QStringLiteral("Miter Gap"), QStringLiteral("mm"), 0.1, 10.0, 0.1, m_miterGapMm});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QString(), liveMetricSeverity(), liveMetricText()});
    return s;
}

void SheetEdgeFlangeTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    recomputePreview();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Edge Flange: Pick sheet edge(s) or choose edge set, then confirm"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void SheetEdgeFlangeTool::onEntityPicked(const PickHit& hit)
{
    if (hit.subEntityIndex >= 0 && hit.subEntityIndex < 4) m_edgeMode = hit.subEntityIndex;
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void SheetEdgeFlangeTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = true;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    if (key == QLatin1String("parentFlange") && m_session) m_parentFlangeChoice = SheetToolSession::parseChoiceIndex(value, m_session->flangeChoiceLabels(part));
    else if (key == QLatin1String("edgeSelection")) m_edgeMode = SheetToolSession::parseChoiceIndex(value, kEdgeChoices);
    else if (key == QLatin1String("angleDeg")) { m_angleDeg = SheetToolSession::parseNumeric(value, QStringLiteral("deg"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("endCondition")) m_endCondition = SheetToolSession::parseChoiceIndex(value, kEndConditions);
    else if (key == QLatin1String("lengthMm")) { m_lengthMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("weldGapMm")) { m_weldGapMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("lengthDatum")) m_lengthDatum = SheetToolSession::parseChoiceIndex(value, kLengthDatums);
    else if (key == QLatin1String("flangePosition")) m_flangePosition = SheetToolSession::parseChoiceIndex(value, kFlangePositions);
    else if (key == QLatin1String("direction")) m_direction = SheetToolSession::parseChoiceIndex(value, kDirections);
    else if (key == QLatin1String("autoMiter")) m_autoMiter = SheetToolSession::parseBool(value, m_autoMiter);
    else if (key == QLatin1String("miterGapMm")) { m_miterGapMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

SheetMetalCore::EdgeFlangeSpec SheetEdgeFlangeTool::buildSpec() const
{
    SheetMetalCore::EdgeFlangeSpec spec;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    spec.parentFlangeId = m_session ? m_session->flangeIdFromChoice(part, m_parentFlangeChoice) : 0;
    if (m_edgeMode <= 3) spec.edgeIndices = {m_edgeMode};
    else if (m_edgeMode == 4) spec.edgeIndices = {0, 1};
    else spec.edgeIndices = {0, 1, 2, 3};
    spec.angleDeg = m_angleDeg;
    spec.lengthMm = m_lengthMm;
    spec.lengthDatum = static_cast<SheetMetalCore::FlangeLengthDatum>(std::clamp(m_lengthDatum, 0, 2));
    spec.flangePosition = static_cast<SheetMetalCore::FlangePosition>(std::clamp(m_flangePosition, 0, 4));
    spec.endCondition = static_cast<SheetMetalCore::EdgeFlangeEndCondition>(std::clamp(m_endCondition, 0, 3));
    spec.direction = (m_direction == 1) ? SheetMetalCore::BendDirection::Down : SheetMetalCore::BendDirection::Up;
    spec.autoMiter = m_autoMiter;
    spec.miterGapMm = m_miterGapMm;
    spec.weldGapMm = m_weldGapMm;
    return spec;
}

SheetMetalCore::EdgeFlangeScanTarget SheetEdgeFlangeTool::buildScanTarget() const
{
    SheetMetalCore::EdgeFlangeScanTarget tgt;
    if (m_session && m_session->scanState) {
        tgt.rawMesh = m_session->scanState->rawMesh;
        tgt.bvh = m_session->scanState->bvh;
        tgt.transform = m_session->scanState->transform;
    }
    return tgt;
}

void SheetEdgeFlangeTool::recomputePreview()
{
    m_previewResult = {};
    if (!m_session) return;
    const auto* part = m_session->activePart();
    if (!part) {
        m_previewResult.errorCode = QStringLiteral("ERR_NO_SHEET");
        m_previewResult.errorMessage = QStringLiteral("Create a Base Flange first.");
        return;
    }
    SheetMetalCore::SheetMetalPart scratch = *part;
    const auto scanTgt = buildScanTarget();
    const auto* tgtPtr = scanTgt.isValid() ? &scanTgt : nullptr;
    m_previewResult = SheetMetalCore::EdgeFlangeBuilder::apply(scratch, buildSpec(), tgtPtr, 0);
}

ValidationSummary SheetEdgeFlangeTool::validate() const
{
    if (!m_session || !m_session->activePart()) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_SHEET"), QStringLiteral("Create a Base Flange first."));
    }
    if (!m_inputsValid) return ValidationSummary::error(QStringLiteral("ERR_INPUT"), QStringLiteral("Invalid numeric value."));
    if (!m_previewResult.valid) {
        return ValidationSummary::error(m_previewResult.errorCode, m_previewResult.errorMessage);
    }
    return ValidationSummary::ok();
}

bool SheetEdgeFlangeTool::isReadyToPreview() const { return m_previewResult.valid && !m_previewResult.foldedShape.IsNull(); }

std::unique_ptr<QUndoCommand> SheetEdgeFlangeTool::commit()
{
    if (!m_session || !validate().valid) return nullptr;
    auto* part = m_session->activePart();
    if (!part) return nullptr;
    const QJsonObject beforeJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    const auto spec = buildSpec();
    const int opId = m_session->recordPartOp(*part, SheetMetalCore::SheetOpKind::EdgeFlange,
                                             QStringLiteral("Edge-Flange%1").arg(part->operations.size() + 1));
    const auto scanTgt = buildScanTarget();
    const auto res = SheetMetalCore::EdgeFlangeBuilder::apply(*part, spec, scanTgt.isValid() ? &scanTgt : nullptr, opId);
    if (!res.valid) return nullptr;
    m_session->refreshMetricsAndDfm();
    const QJsonObject afterJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    m_session->notifyAssemblyChanged();
    return m_session->makeSnapshotUndoCommand(QStringLiteral("Edge Flange"), beforeJson, afterJson);
}

void SheetEdgeFlangeTool::onCancel() { m_previewResult = {}; }

QString SheetEdgeFlangeTool::liveMetricText() const
{
    if (!m_previewResult.valid) return m_previewResult.errorMessage;
    return QStringLiteral("+%1 Flange(s) | Blank %2 x %3 mm | Miter Gap %4 mm")
        .arg(m_previewResult.addedFlangeIds.size())
        .arg(m_previewResult.flatMetrics.developedLengthMm, 0, 'f', 1)
        .arg(m_previewResult.flatMetrics.developedWidthMm, 0, 'f', 1)
        .arg(m_previewResult.measuredMinMiterGapMm, 0, 'f', 2);
}

DiagnosticSeverity SheetEdgeFlangeTool::liveMetricSeverity() const { return m_previewResult.valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Error; }
void SheetEdgeFlangeTool::refreshFromAssembly() { recomputePreview(); }

bool SheetEdgeFlangeTool::buildGhostPreview(SheetGhostPreviewData& out) const
{
    if (!isReadyToPreview()) return false;
    out.primaryCyanShapes.push_back(m_previewResult.foldedShape);
    return true;
}

// ============================================================================
// SheetMiterFlangeTool
// ============================================================================

SheetMiterFlangeTool::SheetMiterFlangeTool(std::shared_ptr<SheetToolSession> session)
    : m_session(std::move(session)) {}

CommandDescriptor SheetMiterFlangeTool::descriptor() const
{
    return {QStringLiteral("sheet.miter_flange"), QStringLiteral("Miter Flange"),
            WorkflowTab::Solid3D, QStringLiteral("Flanges & Bends"), QStringLiteral("sm_miter_flange"),
            QString(), QStringLiteral("Sweep perpendicular open profile around connected edges with Auto-Miter"), false};
}

PropertySchema SheetMiterFlangeTool::propertySchema() const
{
    PropertySchema s;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    s.addField(SegmentedToggleField{QStringLiteral("parentFlange"), QStringLiteral("Parent Flange"),
                                    m_session ? m_session->flangeChoiceLabels(part) : QStringList{QStringLiteral("Base Flange #0")},
                                    m_parentFlangeChoice});
    s.addField(SegmentedToggleField{QStringLiteral("chainMode"), QStringLiteral("Edge Chain"), kMiterChains, m_chainMode});
    s.addField(NumericExprField{QStringLiteral("leg1HeightMm"), QStringLiteral("Leg 1 Height"), QStringLiteral("mm"), 5.0, 500.0, 5.0, m_leg1HeightMm});
    s.addField(NumericExprField{QStringLiteral("leg2ReturnMm"), QStringLiteral("Leg 2 Return Lip"), QStringLiteral("mm"), 0.0, 500.0, 5.0, m_leg2ReturnMm});
    s.addField(SegmentedToggleField{QStringLiteral("flangePosition"), QStringLiteral("Flange Position"), kFlangePositions, m_flangePosition});
    s.addField(NumericExprField{QStringLiteral("gapMm"), QStringLiteral("Miter Gap"), QStringLiteral("mm"), 0.1, 10.0, 0.1, m_gapMm});
    s.addField(SegmentedToggleField{QStringLiteral("direction"), QStringLiteral("Direction"), kDirections, m_direction});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QString(), liveMetricSeverity(), liveMetricText()});
    return s;
}

void SheetMiterFlangeTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}
void SheetMiterFlangeTool::onEntityPicked(const PickHit&) {}

void SheetMiterFlangeTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = true;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    if (key == QLatin1String("parentFlange") && m_session) m_parentFlangeChoice = SheetToolSession::parseChoiceIndex(value, m_session->flangeChoiceLabels(part));
    else if (key == QLatin1String("chainMode")) m_chainMode = SheetToolSession::parseChoiceIndex(value, kMiterChains);
    else if (key == QLatin1String("leg1HeightMm")) { m_leg1HeightMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("leg2ReturnMm")) { m_leg2ReturnMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("flangePosition")) m_flangePosition = SheetToolSession::parseChoiceIndex(value, kFlangePositions);
    else if (key == QLatin1String("gapMm")) { m_gapMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("direction")) m_direction = SheetToolSession::parseChoiceIndex(value, kDirections);
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

SheetMetalCore::MiterFlangeSpec SheetMiterFlangeTool::buildSpec() const
{
    SheetMetalCore::MiterFlangeSpec spec;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    spec.parentFlangeId = m_session ? m_session->flangeIdFromChoice(part, m_parentFlangeChoice) : 0;
    if (m_chainMode == 0) spec.edgeIndices = {0, 1};
    else if (m_chainMode == 1) spec.edgeIndices = {0, 1, 2};
    else spec.edgeIndices = {0, 1, 2, 3};
    spec.profilePolyline2D = {{0.0, 0.0}, {0.0, m_leg1HeightMm}};
    if (m_leg2ReturnMm >= 2.0) spec.profilePolyline2D.push_back({-m_leg2ReturnMm, m_leg1HeightMm});
    spec.flangePosition = static_cast<SheetMetalCore::FlangePosition>(std::clamp(m_flangePosition, 0, 4));
    spec.gapDistanceMm = m_gapMm;
    spec.direction = (m_direction == 1) ? SheetMetalCore::BendDirection::Down : SheetMetalCore::BendDirection::Up;
    return spec;
}

void SheetMiterFlangeTool::recomputePreview()
{
    m_previewResult = {};
    if (!m_session || !m_session->activePart()) { m_previewResult.errorMessage = QStringLiteral("Create a Base Flange first."); return; }
    SheetMetalCore::SheetMetalPart scratch = *m_session->activePart();
    m_previewResult = SheetMetalCore::MiterFlangeBuilder::apply(scratch, buildSpec(), 0);
}

ValidationSummary SheetMiterFlangeTool::validate() const
{
    if (!m_session || !m_session->activePart()) return ValidationSummary::error(QStringLiteral("ERR_NO_SHEET"), QStringLiteral("Create a Base Flange first."));
    if (!m_inputsValid || !m_previewResult.valid) return ValidationSummary::error(m_previewResult.errorCode, m_previewResult.errorMessage);
    return ValidationSummary::ok();
}

bool SheetMiterFlangeTool::isReadyToPreview() const { return m_previewResult.valid && !m_previewResult.foldedShape.IsNull(); }

std::unique_ptr<QUndoCommand> SheetMiterFlangeTool::commit()
{
    if (!m_session || !validate().valid) return nullptr;
    auto* part = m_session->activePart();
    const QJsonObject beforeJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    const int opId = m_session->recordPartOp(*part, SheetMetalCore::SheetOpKind::MiterFlange,
                                             QStringLiteral("Miter-Flange%1").arg(part->operations.size() + 1));
    if (!SheetMetalCore::MiterFlangeBuilder::apply(*part, buildSpec(), opId).valid) return nullptr;
    m_session->refreshMetricsAndDfm();
    const QJsonObject afterJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    m_session->notifyAssemblyChanged();
    return m_session->makeSnapshotUndoCommand(QStringLiteral("Miter Flange"), beforeJson, afterJson);
}

void SheetMiterFlangeTool::onCancel() { m_previewResult = {}; }
QString SheetMiterFlangeTool::liveMetricText() const
{
    if (!m_previewResult.valid) return m_previewResult.errorMessage;
    return QStringLiteral("Miter +%1 Flanges | Min Gap %2 mm").arg(m_previewResult.addedFlangeIds.size()).arg(m_previewResult.measuredMinMiterGapMm, 0, 'f', 2);
}
DiagnosticSeverity SheetMiterFlangeTool::liveMetricSeverity() const { return m_previewResult.valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Error; }
bool SheetMiterFlangeTool::buildGhostPreview(SheetGhostPreviewData& out) const
{
    if (!isReadyToPreview()) return false;
    out.primaryCyanShapes.push_back(m_previewResult.foldedShape);
    return true;
}

} // namespace TubeCAD::App
