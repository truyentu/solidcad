// libs/TubeCAD.App/tools/sheetmetal/SheetHemJogBendTools.cpp
#include "SheetFlangeAndBendTools.h"

#include <TubeCAD/SheetMetalCore/SheetMetalCodec.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::App {

namespace {

const QStringList kDirections = {QStringLiteral("Up"), QStringLiteral("Down")};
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
// SheetHemTool (4 styles: Closed, Open, Tear Drop, Rolled)
// ============================================================================

SheetHemTool::SheetHemTool(std::shared_ptr<SheetToolSession> session,
                           SheetMetalCore::HemType initialType,
                           QString overrideCmdId)
    : m_session(std::move(session)), m_cmdId(std::move(overrideCmdId)), m_hemType(static_cast<int>(initialType)) {}

CommandDescriptor SheetHemTool::descriptor() const
{
    return {m_cmdId, QStringLiteral("Sheet Metal Hem"),
            WorkflowTab::Solid3D, QStringLiteral("Flanges & Bends"), QStringLiteral("sm_hem"),
            QString(), QStringLiteral("Create Closed, Open, Tear Drop, or Rolled Hem on edge"), false};
}

PropertySchema SheetHemTool::propertySchema() const
{
    PropertySchema s;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    s.addField(SegmentedToggleField{QStringLiteral("parentFlange"), QStringLiteral("Flange"),
                                    m_session ? m_session->flangeChoiceLabels(part) : QStringList{QStringLiteral("Base Flange #0")},
                                    m_parentFlangeChoice});
    s.addField(SegmentedToggleField{QStringLiteral("edgeIndex"), QStringLiteral("Edge"), {QStringLiteral("Edge 0"), QStringLiteral("Edge 1"), QStringLiteral("Edge 2"), QStringLiteral("Edge 3")}, m_edgeIndex});
    s.addField(SegmentedToggleField{QStringLiteral("hemType"), QStringLiteral("Hem Type"), kHemTypes, m_hemType});
    s.addField(SegmentedToggleField{QStringLiteral("hemPosition"), QStringLiteral("Position"), kHemPositions, m_hemPosition});
    s.addField(NumericExprField{QStringLiteral("lengthMm"), QStringLiteral("Hem Length"), QStringLiteral("mm"), 2.0, 200.0, 2.0, m_lengthMm});
    s.addField(NumericExprField{QStringLiteral("gapMm"), QStringLiteral("Open Gap"), QStringLiteral("mm"), 0.0, 50.0, 0.25, m_gapMm});
    s.addField(NumericExprField{QStringLiteral("angleDeg"), QStringLiteral("Tear/Roll Angle"), QStringLiteral("deg"), 180.0, 270.0, 5.0, m_angleDeg});
    s.addField(NumericExprField{QStringLiteral("radiusMm"), QStringLiteral("Tear/Roll Radius"), QStringLiteral("mm"), 0.5, 50.0, 0.5, m_radiusMm});
    s.addField(SegmentedToggleField{QStringLiteral("direction"), QStringLiteral("Fold Side"), kDirections, m_direction});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QString(), liveMetricSeverity(), liveMetricText()});
    return s;
}

void SheetHemTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}
void SheetHemTool::onEntityPicked(const PickHit& hit)
{
    if (hit.subEntityIndex >= 0 && hit.subEntityIndex < 4) m_edgeIndex = hit.subEntityIndex;
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SheetHemTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = true;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    if (key == QLatin1String("parentFlange") && m_session) m_parentFlangeChoice = SheetToolSession::parseChoiceIndex(value, m_session->flangeChoiceLabels(part));
    else if (key == QLatin1String("edgeIndex")) m_edgeIndex = SheetToolSession::parseChoiceIndex(value, {QStringLiteral("0"), QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3")});
    else if (key == QLatin1String("hemType")) m_hemType = SheetToolSession::parseChoiceIndex(value, kHemTypes);
    else if (key == QLatin1String("hemPosition")) m_hemPosition = SheetToolSession::parseChoiceIndex(value, kHemPositions);
    else if (key == QLatin1String("lengthMm")) { m_lengthMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("gapMm")) { m_gapMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("angleDeg")) { m_angleDeg = SheetToolSession::parseNumeric(value, QStringLiteral("deg"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("radiusMm")) { m_radiusMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("direction")) m_direction = SheetToolSession::parseChoiceIndex(value, kDirections);
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

SheetMetalCore::HemSpec SheetHemTool::buildSpec() const
{
    SheetMetalCore::HemSpec spec;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    spec.parentFlangeId = m_session ? m_session->flangeIdFromChoice(part, m_parentFlangeChoice) : 0;
    spec.edgeIndices = {m_edgeIndex};
    spec.type = static_cast<SheetMetalCore::HemType>(std::clamp(m_hemType, 0, 3));
    spec.position = static_cast<SheetMetalCore::HemPosition>(std::clamp(m_hemPosition, 0, 1));
    spec.direction = (m_direction == 1) ? SheetMetalCore::BendDirection::Down : SheetMetalCore::BendDirection::Up;
    spec.lengthMm = m_lengthMm;
    spec.gapMm = m_gapMm;
    spec.angleDeg = m_angleDeg;
    spec.radiusMm = m_radiusMm;
    return spec;
}

void SheetHemTool::recomputePreview()
{
    m_previewResult = {};
    if (!m_session || !m_session->activePart()) { m_previewResult.errorMessage = QStringLiteral("Create a Base Flange first."); return; }
    SheetMetalCore::SheetMetalPart scratch = *m_session->activePart();
    m_previewResult = SheetMetalCore::HemBuilder::apply(scratch, buildSpec(), 0);
}

ValidationSummary SheetHemTool::validate() const
{
    if (!m_session || !m_session->activePart()) return ValidationSummary::error(QStringLiteral("ERR_NO_SHEET"), QStringLiteral("Create a Base Flange first."));
    if (!m_inputsValid || !m_previewResult.valid) return ValidationSummary::error(m_previewResult.errorCode, m_previewResult.errorMessage);
    ValidationSummary s = ValidationSummary::ok();
    if (!m_previewResult.warnings.isEmpty()) {
        s.addDiagnostic(DiagnosticSeverity::Warning, QStringLiteral("HEM_WARN"), m_previewResult.warnings.first());
    }
    return s;
}

bool SheetHemTool::isReadyToPreview() const { return m_previewResult.valid && !m_previewResult.foldedShape.IsNull(); }

std::unique_ptr<QUndoCommand> SheetHemTool::commit()
{
    if (!m_session || !validate().valid) return nullptr;
    auto* part = m_session->activePart();
    const QJsonObject beforeJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    const int opId = m_session->recordPartOp(*part, SheetMetalCore::SheetOpKind::Hem,
                                             QStringLiteral("Hem%1").arg(part->operations.size() + 1));
    if (!SheetMetalCore::HemBuilder::apply(*part, buildSpec(), opId).valid) return nullptr;
    m_session->refreshMetricsAndDfm();
    const QJsonObject afterJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    m_session->notifyAssemblyChanged();
    return m_session->makeSnapshotUndoCommand(QStringLiteral("Hem"), beforeJson, afterJson);
}

void SheetHemTool::onCancel() { m_previewResult = {}; }
QString SheetHemTool::liveMetricText() const
{
    if (!m_previewResult.valid) return m_previewResult.errorMessage;
    QString msg = QStringLiteral("%1 Hem | Blank %2 x %3 mm")
        .arg(kHemTypes.value(m_hemType))
        .arg(m_previewResult.flatMetrics.developedLengthMm, 0, 'f', 1)
        .arg(m_previewResult.flatMetrics.developedWidthMm, 0, 'f', 1);
    if (!m_previewResult.warnings.isEmpty()) msg += QStringLiteral(" | ") + m_previewResult.warnings.first();
    return msg;
}
DiagnosticSeverity SheetHemTool::liveMetricSeverity() const
{
    if (!m_previewResult.valid) return DiagnosticSeverity::Error;
    return m_previewResult.warnings.isEmpty() ? DiagnosticSeverity::Info : DiagnosticSeverity::Warning;
}
bool SheetHemTool::buildGhostPreview(SheetGhostPreviewData& out) const
{
    if (!isReadyToPreview()) return false;
    out.primaryCyanShapes.push_back(m_previewResult.foldedShape);
    return true;
}

// ============================================================================
// SheetJogAndSketchedBendTool (Jog S-Bend + Sketched Bend)
// ============================================================================

SheetJogAndSketchedBendTool::SheetJogAndSketchedBendTool(std::shared_ptr<SheetToolSession> session, Mode mode)
    : m_session(std::move(session)), m_mode(mode), m_bendAngleDeg(mode == Mode::Jog ? 90.0 : 45.0) {}

CommandDescriptor SheetJogAndSketchedBendTool::descriptor() const
{
    if (m_mode == Mode::Jog) {
        return {QStringLiteral("sheet.jog"), QStringLiteral("Sheet Metal Jog"),
                WorkflowTab::Solid3D, QStringLiteral("Flanges & Bends"), QStringLiteral("sm_jog"),
                QString(), QStringLiteral("Dual-bend S-offset Jog with Fix Projected Length"), false};
    }
    return {QStringLiteral("sheet.sketched_bend"), QStringLiteral("Sketched Bend"),
            WorkflowTab::Solid3D, QStringLiteral("Flanges & Bends"), QStringLiteral("sm_sketched_bend"),
            QString(), QStringLiteral("Fold a planar sheet face along a sketch bend line"), false};
}

PropertySchema SheetJogAndSketchedBendTool::propertySchema() const
{
    PropertySchema s;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    s.addField(SegmentedToggleField{QStringLiteral("hostFlange"), QStringLiteral("Fixed Face"),
                                    m_session ? m_session->flangeChoiceLabels(part) : QStringList{QStringLiteral("Base Flange #0")},
                                    m_hostFlangeChoice});
    s.addField(NumericExprField{QStringLiteral("lineOffsetXMm"), QStringLiteral("Bend Line X"), QStringLiteral("mm"), -1000.0, 1000.0, 5.0, m_lineOffsetXMm});
    if (m_mode == Mode::Jog) {
        s.addField(NumericExprField{QStringLiteral("offsetDistanceMm"), QStringLiteral("Jog Offset"), QStringLiteral("mm"), 2.0, 500.0, 2.0, m_offsetDistanceMm});
        s.addField(SegmentedToggleField{QStringLiteral("dimMode"), QStringLiteral("Offset Dimension"), kJogDimModes, m_dimMode});
        s.addField(CheckboxField{QStringLiteral("fixProjectedLength"), QStringLiteral("Fix Projected Length"), m_fixProjectedLength});
    }
    s.addField(NumericExprField{QStringLiteral("bendAngleDeg"), QStringLiteral("Bend Angle"), QStringLiteral("deg"), 5.0, 175.0, 5.0, m_bendAngleDeg});
    s.addField(SegmentedToggleField{QStringLiteral("positionMode"), QStringLiteral("Bend Position"), kBendPosModes, m_positionMode});
    s.addField(SegmentedToggleField{QStringLiteral("direction"), QStringLiteral("Bend Direction"), kDirections, m_direction});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QString(), liveMetricSeverity(), liveMetricText()});
    return s;
}

void SheetJogAndSketchedBendTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}
void SheetJogAndSketchedBendTool::onEntityPicked(const PickHit&) {}

void SheetJogAndSketchedBendTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = true;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    if (key == QLatin1String("hostFlange") && m_session) m_hostFlangeChoice = SheetToolSession::parseChoiceIndex(value, m_session->flangeChoiceLabels(part));
    else if (key == QLatin1String("lineOffsetXMm")) { m_lineOffsetXMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("offsetDistanceMm")) { m_offsetDistanceMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("bendAngleDeg")) { m_bendAngleDeg = SheetToolSession::parseNumeric(value, QStringLiteral("deg"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("dimMode")) m_dimMode = SheetToolSession::parseChoiceIndex(value, kJogDimModes);
    else if (key == QLatin1String("positionMode")) m_positionMode = SheetToolSession::parseChoiceIndex(value, kBendPosModes);
    else if (key == QLatin1String("direction")) m_direction = SheetToolSession::parseChoiceIndex(value, kDirections);
    else if (key == QLatin1String("fixProjectedLength")) m_fixProjectedLength = SheetToolSession::parseBool(value, m_fixProjectedLength);
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void SheetJogAndSketchedBendTool::recomputePreview()
{
    m_previewResult = {};
    if (!m_session || !m_session->activePart()) { m_previewResult.errorMessage = QStringLiteral("Create a Base Flange first."); return; }
    SheetMetalCore::SheetMetalPart scratch = *m_session->activePart();
    const int hostId = m_session->flangeIdFromChoice(&scratch, m_hostFlangeChoice);
    if (m_mode == Mode::Jog) {
        SheetMetalCore::JogSpec spec;
        spec.hostFlangeId = hostId;
        spec.lineStartLocal2D = {m_lineOffsetXMm, -200.0};
        spec.lineEndLocal2D = {m_lineOffsetXMm, 200.0};
        spec.fixedSidePointLocal2D = {m_lineOffsetXMm - 20.0, 0.0};
        spec.offsetDistanceMm = m_offsetDistanceMm;
        spec.dimensionMode = static_cast<SheetMetalCore::JogOffsetDimension>(std::clamp(m_dimMode, 0, 2));
        spec.jogPosition = static_cast<SheetMetalCore::JogPosition>(std::clamp(m_positionMode, 0, 3));
        spec.fixProjectedLength = m_fixProjectedLength;
        spec.jogAngleDeg = m_bendAngleDeg;
        spec.direction = (m_direction == 1) ? SheetMetalCore::BendDirection::Down : SheetMetalCore::BendDirection::Up;
        m_previewResult = SheetMetalCore::JogAndSketchedBendBuilder::applyJog(scratch, spec, 0);
    } else {
        SheetMetalCore::SketchedBendSpec spec;
        spec.hostFlangeId = hostId;
        spec.fixedSidePointLocal2D = {m_lineOffsetXMm - 20.0, 0.0};
        SheetMetalCore::SketchedBendLine line;
        line.startLocal2D = {m_lineOffsetXMm, -200.0};
        line.endLocal2D = {m_lineOffsetXMm, 200.0};
        line.bendAngleDeg = m_bendAngleDeg;
        line.position = static_cast<SheetMetalCore::SketchedBendPosition>(std::clamp(m_positionMode, 0, 3));
        line.direction = (m_direction == 1) ? SheetMetalCore::BendDirection::Down : SheetMetalCore::BendDirection::Up;
        spec.bendLines.push_back(line);
        m_previewResult = SheetMetalCore::JogAndSketchedBendBuilder::applySketchedBend(scratch, spec, 0);
    }
}

ValidationSummary SheetJogAndSketchedBendTool::validate() const
{
    if (!m_session || !m_session->activePart()) return ValidationSummary::error(QStringLiteral("ERR_NO_SHEET"), QStringLiteral("Create a Base Flange first."));
    if (!m_inputsValid || !m_previewResult.valid) return ValidationSummary::error(m_previewResult.errorCode, m_previewResult.errorMessage);
    return ValidationSummary::ok();
}

bool SheetJogAndSketchedBendTool::isReadyToPreview() const { return m_previewResult.valid && !m_previewResult.foldedShape.IsNull(); }

std::unique_ptr<QUndoCommand> SheetJogAndSketchedBendTool::commit()
{
    if (!m_session || !validate().valid) return nullptr;
    auto* part = m_session->activePart();
    const QJsonObject beforeJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    const int hostId = m_session->flangeIdFromChoice(part, m_hostFlangeChoice);
    const int opId = m_session->recordPartOp(
        *part,
        m_mode == Mode::Jog ? SheetMetalCore::SheetOpKind::Jog : SheetMetalCore::SheetOpKind::SketchedBend,
        m_mode == Mode::Jog ? QStringLiteral("Jog%1").arg(part->operations.size() + 1)
                            : QStringLiteral("Sketched-Bend%1").arg(part->operations.size() + 1));
    SheetMetalCore::JogOrSketchedBendResult res;
    if (m_mode == Mode::Jog) {
        SheetMetalCore::JogSpec spec;
        spec.hostFlangeId = hostId;
        spec.lineStartLocal2D = {m_lineOffsetXMm, -200.0}; spec.lineEndLocal2D = {m_lineOffsetXMm, 200.0};
        spec.fixedSidePointLocal2D = {m_lineOffsetXMm - 20.0, 0.0};
        spec.offsetDistanceMm = m_offsetDistanceMm;
        spec.dimensionMode = static_cast<SheetMetalCore::JogOffsetDimension>(std::clamp(m_dimMode, 0, 2));
        spec.jogPosition = static_cast<SheetMetalCore::JogPosition>(std::clamp(m_positionMode, 0, 3));
        spec.fixProjectedLength = m_fixProjectedLength;
        spec.jogAngleDeg = m_bendAngleDeg;
        spec.direction = (m_direction == 1) ? SheetMetalCore::BendDirection::Down : SheetMetalCore::BendDirection::Up;
        res = SheetMetalCore::JogAndSketchedBendBuilder::applyJog(*part, spec, opId);
    } else {
        SheetMetalCore::SketchedBendSpec spec;
        spec.hostFlangeId = hostId;
        spec.fixedSidePointLocal2D = {m_lineOffsetXMm - 20.0, 0.0};
        SheetMetalCore::SketchedBendLine line;
        line.startLocal2D = {m_lineOffsetXMm, -200.0}; line.endLocal2D = {m_lineOffsetXMm, 200.0};
        line.bendAngleDeg = m_bendAngleDeg;
        line.position = static_cast<SheetMetalCore::SketchedBendPosition>(std::clamp(m_positionMode, 0, 3));
        line.direction = (m_direction == 1) ? SheetMetalCore::BendDirection::Down : SheetMetalCore::BendDirection::Up;
        spec.bendLines.push_back(line);
        res = SheetMetalCore::JogAndSketchedBendBuilder::applySketchedBend(*part, spec, opId);
    }
    if (!res.valid) return nullptr;
    m_session->refreshMetricsAndDfm();
    const QJsonObject afterJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    m_session->notifyAssemblyChanged();
    return m_session->makeSnapshotUndoCommand(m_mode == Mode::Jog ? QStringLiteral("Jog") : QStringLiteral("Sketched Bend"), beforeJson, afterJson);
}

void SheetJogAndSketchedBendTool::onCancel() { m_previewResult = {}; }
QString SheetJogAndSketchedBendTool::liveMetricText() const
{
    if (!m_previewResult.valid) return m_previewResult.errorMessage;
    return QStringLiteral("+%1 Bend(s) | Span %2 mm | Blank %3 mm")
        .arg(m_previewResult.addedBendIds.size())
        .arg(m_previewResult.projectedSpanMm, 0, 'f', 1)
        .arg(m_previewResult.flatMetrics.developedLengthMm, 0, 'f', 1);
}
DiagnosticSeverity SheetJogAndSketchedBendTool::liveMetricSeverity() const { return m_previewResult.valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Error; }
bool SheetJogAndSketchedBendTool::buildGhostPreview(SheetGhostPreviewData& out) const
{
    if (!isReadyToPreview()) return false;
    out.primaryCyanShapes.push_back(m_previewResult.foldedShape);
    return true;
}

} // namespace TubeCAD::App
