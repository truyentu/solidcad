// libs/TubeCAD.App/tools/sheetmetal/SheetCornerAndCutTools.cpp
#include "SheetCornerAndCutTools.h"

#include <TubeCAD/SheetMetalCore/SheetMetalCodec.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::App {

namespace {

const QStringList kClosedModes = {QStringLiteral("Butt"), QStringLiteral("Overlap"), QStringLiteral("Underlap")};
const QStringList kBreakModes = {QStringLiteral("Chamfer"), QStringLiteral("Fillet")};
const QStringList kReliefKinds = {
    QStringLiteral("Circular"), QStringLiteral("Rectangular"),
    QStringLiteral("Obround"), QStringLiteral("Tear"), QStringLiteral("Bend Waist")
};
const QStringList kCutKinds = {QStringLiteral("Across Bend (Rect)"), QStringLiteral("Planar Hole (Circle)"), QStringLiteral("Planar Slot")};
const QStringList kNotchShapes = {QStringLiteral("Triangular"), QStringLiteral("Circular"), QStringLiteral("Rectangular")};
const QStringList kEtchSources = {QStringLiteral("Part ID Text (Vector)"), QStringLiteral("Auto Weld Locator Ticks")};
const QStringList kUnfoldActions = {QStringLiteral("Unfold Bends"), QStringLiteral("Fold Back"), QStringLiteral("Toggle No Bends")};

} // namespace

// ============================================================================
// SheetCornerOpTool (ClosedCorner, WeldedCorner, BreakCorner, CornerRelief)
// ============================================================================

SheetCornerOpTool::SheetCornerOpTool(std::shared_ptr<SheetToolSession> session, Variant variant)
    : m_session(std::move(session)), m_variant(variant)
{
    if (variant == Variant::WeldedCorner) { m_sizeOrGapMm = 2.0; m_flagA = true; }
    else if (variant == Variant::BreakCorner) { m_sizeOrGapMm = 5.0; }
    else if (variant == Variant::CornerRelief) { m_sizeOrGapMm = 4.5; m_depthOrRatio = 4.5; m_flagA = true; }
}

CommandDescriptor SheetCornerOpTool::descriptor() const
{
    switch (m_variant) {
    case Variant::ClosedCorner:
        return {QStringLiteral("sheet.closed_corner"), QStringLiteral("Closed Corner"),
                WorkflowTab::Solid3D, QStringLiteral("Corners & Cuts"), QStringLiteral("sm_corners"),
                QString(), QStringLiteral("Extend adjacent flanges into Butt, Overlap, or Underlap corner (UP-03)"), false};
    case Variant::WeldedCorner:
        return {QStringLiteral("sheet.welded_corner"), QStringLiteral("Welded Corner"),
                WorkflowTab::Solid3D, QStringLiteral("Corners & Cuts"), QStringLiteral("sm_corners"),
                QString(), QStringLiteral("Add TIG weld bead across closed sheet-metal corner"), false};
    case Variant::BreakCorner:
        return {QStringLiteral("sheet.break_corner"), QStringLiteral("Break Corner / Trim"),
                WorkflowTab::Solid3D, QStringLiteral("Corners & Cuts"), QStringLiteral("sm_corners"),
                QString(), QStringLiteral("Chamfer or fillet sharp outer sheet corners"), false};
    case Variant::CornerRelief:
        return {QStringLiteral("sheet.corner_relief"), QStringLiteral("Corner Relief"),
                WorkflowTab::Solid3D, QStringLiteral("Corners & Cuts"), QStringLiteral("sm_corners"),
                QString(), QStringLiteral("Apply Circular, Rectangular, Obround, Tear, or Bend-Waist relief"), false};
    }
    return {};
}

PropertySchema SheetCornerOpTool::propertySchema() const
{
    PropertySchema s;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    const QStringList fls = m_session ? m_session->flangeChoiceLabels(part) : QStringList{QStringLiteral("Base Flange #0")};
    const int defA = std::clamp(m_flangeAChoice, 0, std::max(0, static_cast<int>(fls.size()) - 1));
    const int defB = std::clamp(m_flangeBChoice, 0, std::max(0, static_cast<int>(fls.size()) - 1));

    s.addField(SegmentedToggleField{QStringLiteral("flangeA"), QStringLiteral("Flange A"), fls, defA});
    if (m_variant != Variant::BreakCorner) {
        s.addField(SegmentedToggleField{QStringLiteral("flangeB"), QStringLiteral("Flange B"), fls, defB});
    }
    if (m_variant == Variant::ClosedCorner) {
        s.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Corner Type"), kClosedModes, m_modeIndex});
        s.addField(NumericExprField{QStringLiteral("sizeOrGap"), QStringLiteral("Gap Distance"), QStringLiteral("mm"), 0.05, 10.0, 0.1, m_sizeOrGapMm});
        s.addField(NumericExprField{QStringLiteral("depthOrRatio"), QStringLiteral("Overlap Ratio"), QString(), 0.0, 1.0, 0.1, m_depthOrRatio});
        s.addField(CheckboxField{QStringLiteral("flagA"), QStringLiteral("Open Bend Region"), m_flagA});
    } else if (m_variant == Variant::WeldedCorner) {
        s.addField(NumericExprField{QStringLiteral("sizeOrGap"), QStringLiteral("Weld Radius"), QStringLiteral("mm"), 0.5, 15.0, 0.5, m_sizeOrGapMm});
        s.addField(CheckboxField{QStringLiteral("flagA"), QStringLiteral("Stop at Bend"), m_flagA});
    } else if (m_variant == Variant::BreakCorner) {
        s.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Break Type"), kBreakModes, m_modeIndex});
        s.addField(NumericExprField{QStringLiteral("sizeOrGap"), QStringLiteral("Distance / Radius"), QStringLiteral("mm"), 0.5, 100.0, 1.0, m_sizeOrGapMm});
    } else {
        s.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Relief Kind"), kReliefKinds, m_modeIndex});
        s.addField(NumericExprField{QStringLiteral("sizeOrGap"), QStringLiteral("Diameter / Width"), QStringLiteral("mm"), 1.0, 40.0, 0.5, m_sizeOrGapMm});
        s.addField(NumericExprField{QStringLiteral("depthOrRatio"), QStringLiteral("Relief Depth"), QStringLiteral("mm"), 1.0, 40.0, 0.5, m_depthOrRatio});
        s.addField(CheckboxField{QStringLiteral("flagA"), QStringLiteral("Collect All Corners"), m_flagA});
    }
    s.addField(LiveMetricBanner{QStringLiteral("status"), QString(), liveMetricSeverity(), liveMetricText()});
    return s;
}

void SheetCornerOpTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_session && m_session->activePart() && m_session->activePart()->flangeTree.size() >= 3) {
        m_flangeAChoice = 1; m_flangeBChoice = 2;
    } else if (m_session && m_session->activePart() && m_session->activePart()->flangeTree.size() >= 2) {
        m_flangeAChoice = 0; m_flangeBChoice = 1;
    }
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}
void SheetCornerOpTool::onEntityPicked(const PickHit&) {}

void SheetCornerOpTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = true;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    const QStringList fls = m_session ? m_session->flangeChoiceLabels(part) : QStringList{};
    if (key == QLatin1String("flangeA")) m_flangeAChoice = SheetToolSession::parseChoiceIndex(value, fls);
    else if (key == QLatin1String("flangeB")) m_flangeBChoice = SheetToolSession::parseChoiceIndex(value, fls);
    else if (key == QLatin1String("mode")) m_modeIndex = SheetToolSession::parseChoiceIndex(value, kReliefKinds);
    else if (key == QLatin1String("sizeOrGap")) { m_sizeOrGapMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("depthOrRatio")) { m_depthOrRatio = SheetToolSession::parseNumeric(value, QString(), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("flagA")) m_flagA = SheetToolSession::parseBool(value, m_flagA);
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

SheetMetalCore::CornerOpResult SheetCornerOpTool::executeOnPart(SheetMetalCore::SheetMetalPart& part, int opId) const
{
    const int idA = m_session->flangeIdFromChoice(&part, m_flangeAChoice);
    const int idB = m_session->flangeIdFromChoice(&part, m_flangeBChoice);
    if (m_variant == Variant::ClosedCorner) {
        SheetMetalCore::ClosedCornerSpec spec{idA, idB, static_cast<SheetMetalCore::ClosedCornerMode>(std::clamp(m_modeIndex, 0, 2)), m_sizeOrGapMm, std::clamp(m_depthOrRatio, 0.0, 1.0), m_flagA};
        return SheetMetalCore::SheetCornerReliefOps::applyClosedCorner(part, spec, opId);
    }
    if (m_variant == Variant::WeldedCorner) {
        SheetMetalCore::WeldedCornerSpec spec{idA, idB, m_sizeOrGapMm, m_flagA, true};
        return SheetMetalCore::SheetCornerReliefOps::applyWeldedCorner(part, spec, opId);
    }
    if (m_variant == Variant::BreakCorner) {
        SheetMetalCore::BreakCornerSpec spec{idA, {}, static_cast<SheetMetalCore::BreakCornerMode>(std::clamp(m_modeIndex, 0, 1)), m_sizeOrGapMm};
        return SheetMetalCore::SheetCornerReliefOps::applyBreakCorner(part, spec, opId);
    }
    SheetMetalCore::CornerReliefSpec spec;
    spec.flangeAId = idA; spec.flangeBId = idB;
    spec.kind = static_cast<SheetMetalCore::CornerReliefKind>(std::clamp(m_modeIndex, 0, 4));
    spec.diameterOrWidthMm = m_sizeOrGapMm; spec.depthMm = m_depthOrRatio; spec.collectAllCorners = m_flagA;
    return SheetMetalCore::SheetCornerReliefOps::applyCornerRelief(part, spec, opId);
}

void SheetCornerOpTool::recomputePreview()
{
    m_previewResult = {};
    if (!m_session || !m_session->activePart()) { m_previewResult.errorMessage = QStringLiteral("Create a Sheet-Metal body first."); return; }
    SheetMetalCore::SheetMetalPart scratch = *m_session->activePart();
    m_previewResult = executeOnPart(scratch, 0);
}

ValidationSummary SheetCornerOpTool::validate() const
{
    if (!m_session || !m_session->activePart()) return ValidationSummary::error(QStringLiteral("ERR_NO_SHEET"), QStringLiteral("Create a Sheet-Metal body first."));
    if (!m_inputsValid || !m_previewResult.valid) return ValidationSummary::error(m_previewResult.errorCode, m_previewResult.errorMessage);
    return ValidationSummary::ok();
}

bool SheetCornerOpTool::isReadyToPreview() const { return m_previewResult.valid && !m_previewResult.foldedShape.IsNull(); }

std::unique_ptr<QUndoCommand> SheetCornerOpTool::commit()
{
    if (!m_session || !validate().valid) return nullptr;
    auto* part = m_session->activePart();
    const QJsonObject beforeJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    const SheetMetalCore::SheetOpKind kind =
        (m_variant == Variant::ClosedCorner) ? SheetMetalCore::SheetOpKind::ClosedCorner :
        (m_variant == Variant::WeldedCorner) ? SheetMetalCore::SheetOpKind::WeldedCorner :
        (m_variant == Variant::BreakCorner)  ? SheetMetalCore::SheetOpKind::BreakCorner :
                                               SheetMetalCore::SheetOpKind::CornerRelief;
    const int opId = m_session->recordPartOp(*part, kind, descriptor().label);
    if (!executeOnPart(*part, opId).valid) return nullptr;
    m_session->refreshMetricsAndDfm();
    const QJsonObject afterJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    m_session->notifyAssemblyChanged();
    return m_session->makeSnapshotUndoCommand(descriptor().label, beforeJson, afterJson);
}

void SheetCornerOpTool::onCancel() { m_previewResult = {}; }
QString SheetCornerOpTool::liveMetricText() const
{
    if (!m_previewResult.valid) return m_previewResult.errorMessage;
    return QStringLiteral("Corner OK | Gap %1 mm | Modified: %2").arg(m_previewResult.measuredGapMm, 0, 'f', 2).arg(m_previewResult.modifiedCornerCount);
}
DiagnosticSeverity SheetCornerOpTool::liveMetricSeverity() const { return m_previewResult.valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Error; }
bool SheetCornerOpTool::buildGhostPreview(SheetGhostPreviewData& out) const
{
    if (!isReadyToPreview()) return false;
    out.primaryCyanShapes.push_back(m_previewResult.foldedShape);
    return true;
}

// ============================================================================
// SheetCutEtchNotchTool (Normal Cut, Bend Notch, Laser Etch, Unfold/Fold)
// ============================================================================

SheetCutEtchNotchTool::SheetCutEtchNotchTool(std::shared_ptr<SheetToolSession> session, Variant variant)
    : m_session(std::move(session)), m_variant(variant)
{
    if (variant == Variant::BendNotch) { m_dimAMm = 3.0; m_dimBMm = 2.0; }
    else if (variant == Variant::LaserEtch) { m_dimAMm = 6.0; m_dimBMm = 10.0; }
}

CommandDescriptor SheetCutEtchNotchTool::descriptor() const
{
    switch (m_variant) {
    case Variant::NormalCut:
        return {QStringLiteral("sheet.normal_cut"), QStringLiteral("Normal Cut"),
                WorkflowTab::Solid3D, QStringLiteral("Corners & Cuts"), QStringLiteral("sm_normal_cut"),
                QString(), QStringLiteral("Laser-true Normal Cut across bends with perpendicular flat walls"), false};
    case Variant::BendNotch:
        return {QStringLiteral("sheet.bend_notch"), QStringLiteral("Bend Notch"),
                WorkflowTab::Solid3D, QStringLiteral("Corners & Cuts"), QStringLiteral("sm_bend_notch"),
                QString(), QStringLiteral("Add Triangular, Circular, or Rectangular Bend Notches (SW 2025/2026)"), false};
    case Variant::LaserEtch:
        return {QStringLiteral("sheet.laser_etch"), QStringLiteral("Laser Etch (UP-03)"),
                WorkflowTab::Solid3D, QStringLiteral("Corners & Cuts"), QStringLiteral("sm_laser_etch"),
                QString(), QStringLiteral("Zero-volume fiber laser marking on DXF ETCH layer"), false};
    case Variant::UnfoldFold:
        return {QStringLiteral("sheet.unfold_fold"), QStringLiteral("Unfold / Fold"),
                WorkflowTab::Solid3D, QStringLiteral("Flanges & Bends"), QStringLiteral("sm_unfold_fold"),
                QString(), QStringLiteral("Temporarily unfold bends for across-bend features, then fold back"), false};
    }
    return {};
}

PropertySchema SheetCutEtchNotchTool::propertySchema() const
{
    PropertySchema s;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    const QStringList fls = m_session ? m_session->flangeChoiceLabels(part) : QStringList{QStringLiteral("Base Flange #0")};
    s.addField(SegmentedToggleField{QStringLiteral("hostFlange"), QStringLiteral("Host Flange"), fls, m_hostFlangeChoice});

    if (m_variant == Variant::NormalCut) {
        s.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Cut Mode"), kCutKinds, m_modeIndex});
        s.addField(NumericExprField{QStringLiteral("dimA"), QStringLiteral("Length / Dia"), QStringLiteral("mm"), 1.0, 500.0, 2.0, m_dimAMm});
        s.addField(NumericExprField{QStringLiteral("dimB"), QStringLiteral("Width"), QStringLiteral("mm"), 1.0, 500.0, 2.0, m_dimBMm});
        s.addField(NumericExprField{QStringLiteral("centerX"), QStringLiteral("Center X"), QStringLiteral("mm"), -500.0, 500.0, 5.0, m_centerXMm});
        s.addField(NumericExprField{QStringLiteral("centerY"), QStringLiteral("Center Y"), QStringLiteral("mm"), -500.0, 500.0, 5.0, m_centerYMm});
        s.addField(CheckboxField{QStringLiteral("flagA"), QStringLiteral("Link to Thickness (Normal Cut)"), m_flagA});
    } else if (m_variant == Variant::BendNotch) {
        s.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Notch Shape"), kNotchShapes, m_modeIndex});
        s.addField(NumericExprField{QStringLiteral("dimA"), QStringLiteral("Notch Width"), QStringLiteral("mm"), 0.5, 25.0, 0.5, m_dimAMm});
        s.addField(NumericExprField{QStringLiteral("dimB"), QStringLiteral("Notch Depth"), QStringLiteral("mm"), 0.5, 25.0, 0.5, m_dimBMm});
        s.addField(CheckboxField{QStringLiteral("flagA"), QStringLiteral("Collect All Bends"), m_flagA});
    } else if (m_variant == Variant::LaserEtch) {
        s.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Etch Source"), kEtchSources, m_modeIndex});
        s.addField(NumericExprField{QStringLiteral("dimA"), QStringLiteral("Text Height"), QStringLiteral("mm"), 2.0, 50.0, 1.0, m_dimAMm});
        s.addField(NumericExprField{QStringLiteral("centerX"), QStringLiteral("Origin X"), QStringLiteral("mm"), -500.0, 500.0, 5.0, m_centerXMm});
        s.addField(NumericExprField{QStringLiteral("centerY"), QStringLiteral("Origin Y"), QStringLiteral("mm"), -500.0, 500.0, 5.0, m_centerYMm});
    } else {
        s.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Action"), kUnfoldActions, m_modeIndex});
        s.addField(CheckboxField{QStringLiteral("flagA"), QStringLiteral("Collect All Bends"), m_flagA});
    }
    s.addField(LiveMetricBanner{QStringLiteral("status"), QString(), liveMetricSeverity(), liveMetricText()});
    return s;
}

void SheetCutEtchNotchTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}
void SheetCutEtchNotchTool::onEntityPicked(const PickHit&) {}

void SheetCutEtchNotchTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = true;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    const QStringList fls = m_session ? m_session->flangeChoiceLabels(part) : QStringList{};
    if (key == QLatin1String("hostFlange")) m_hostFlangeChoice = SheetToolSession::parseChoiceIndex(value, fls);
    else if (key == QLatin1String("mode")) m_modeIndex = SheetToolSession::parseChoiceIndex(value, kCutKinds);
    else if (key == QLatin1String("dimA")) { m_dimAMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("dimB")) { m_dimBMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("centerX")) { m_centerXMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("centerY")) { m_centerYMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("flagA")) m_flagA = SheetToolSession::parseBool(value, m_flagA);
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void SheetCutEtchNotchTool::recomputePreview()
{
    m_previewOk = false; m_previewMsg.clear(); m_previewShape = TopoDS_Shape(); m_previewEtchLines.clear();
    if (!m_session || !m_session->activePart()) { m_previewMsg = QStringLiteral("Create a Sheet-Metal body first."); return; }
    SheetMetalCore::SheetMetalPart scratch = *m_session->activePart();
    const int hostId = m_session->flangeIdFromChoice(&scratch, m_hostFlangeChoice);

    if (m_variant == Variant::NormalCut) {
        SheetMetalCore::NormalCutSpec spec;
        spec.hostFlangeId = hostId;
        spec.targetBendId = (m_modeIndex == 0 && !scratch.bendTree.empty()) ? scratch.bendTree.front().id : -1;
        spec.kind = (m_modeIndex == 1) ? SheetMetalCore::CutOpeningKind::Circle
                  : (m_modeIndex == 2) ? SheetMetalCore::CutOpeningKind::Slot
                                       : SheetMetalCore::CutOpeningKind::Polygon;
        spec.center2D = {m_centerXMm, m_centerYMm};
        spec.lengthMm = m_dimAMm; spec.widthMm = m_dimBMm; spec.circleRadiusMm = 0.5 * m_dimAMm;
        spec.linkToThickness = m_flagA;
        const auto res = SheetMetalCore::SheetCutEtchNotchOps::applyNormalCut(scratch, spec, 0);
        m_previewOk = res.valid; m_previewShape = res.foldedShape;
        m_previewMsg = res.valid ? QStringLiteral("Normal Cut OK | Flat Wall %1 deg").arg(res.flatWallAngleDeg, 0, 'f', 1) : res.errorMessage;
    } else if (m_variant == Variant::BendNotch) {
        SheetMetalCore::BendNotchSpec spec;
        spec.collectAllBends = m_flagA;
        spec.shape = static_cast<SheetMetalCore::BendNotchShape>(std::clamp(m_modeIndex, 0, 2));
        spec.widthMm = m_dimAMm; spec.depthMm = m_dimBMm; spec.radiusMm = 0.5 * m_dimAMm;
        const auto res = SheetMetalCore::SheetCutEtchNotchOps::applyBendNotch(scratch, spec, 0);
        m_previewOk = res.valid; m_previewShape = res.foldedShape;
        m_previewMsg = res.valid ? QStringLiteral("Added %1 Bend Notch(es)").arg(res.addedNotchCount) : res.errorMessage;
    } else if (m_variant == Variant::LaserEtch) {
        SheetMetalCore::LaserEtchSpec spec;
        spec.hostFlangeId = hostId;
        spec.source = (m_modeIndex == 1) ? SheetMetalCore::LaserEtchSource::AutoWeldLocatorTicks : SheetMetalCore::LaserEtchSource::PartIdText;
        spec.text = scratch.name.isEmpty() ? m_etchText : scratch.name;
        spec.originLocal2D = {m_centerXMm, m_centerYMm};
        spec.textHeightMm = m_dimAMm;
        const auto res = SheetMetalCore::SheetCutEtchNotchOps::applyLaserEtch(scratch, spec, 0);
        m_previewOk = res.valid; m_previewShape = scratch.foldedShape;
        if (res.valid) {
            const auto* fl = scratch.findFlangeById(hostId);
            for (const auto& st : scratch.etchStrokes) {
                if (st.hostFlangeId != hostId || !fl) continue;
                std::vector<Eigen::Vector3d> pts3;
                for (const auto& p2 : st.pointsLocal2D) {
                    const auto o = fl->localPlane.origin();
                    const auto ux = fl->localPlane.xAxis();
                    const auto uy = fl->localPlane.yAxis();
                    pts3.emplace_back(o.x() + ux.x() * p2.x + uy.x() * p2.y,
                                      o.y() + ux.y() * p2.x + uy.y() * p2.y,
                                      o.z() + ux.z() * p2.x + uy.z() * p2.y);
                }
                if (pts3.size() >= 2) m_previewEtchLines.push_back(std::move(pts3));
            }
        }
        m_previewMsg = res.valid ? QStringLiteral("Laser Etch: %1 strokes (Volume Delta = 0.0 mm3)").arg(res.addedEtchStrokeCount) : res.errorMessage;
    } else {
        SheetMetalCore::UnfoldFoldSpec spec;
        spec.fixedFlangeId = hostId; spec.collectAllBends = m_flagA;
        if (m_modeIndex == 2) {
            QString err;
            m_previewOk = SheetMetalCore::SheetCutEtchNotchOps::setNoBends(scratch, !scratch.noBendsActive, &err);
            m_previewShape = scratch.foldedShape;
            m_previewMsg = m_previewOk ? QStringLiteral("No Bends -> %1").arg(scratch.noBendsActive ? QStringLiteral("ON") : QStringLiteral("OFF")) : err;
        } else {
            const auto res = (m_modeIndex == 0)
                ? SheetMetalCore::SheetCutEtchNotchOps::applyUnfold(scratch, spec, 0)
                : SheetMetalCore::SheetCutEtchNotchOps::applyFold(scratch, spec, 0);
            m_previewOk = res.valid; m_previewShape = res.foldedShape;
            m_previewMsg = res.valid ? QStringLiteral("%1 OK").arg(kUnfoldActions.value(m_modeIndex)) : res.errorMessage;
        }
    }
}

ValidationSummary SheetCutEtchNotchTool::validate() const
{
    if (!m_session || !m_session->activePart()) return ValidationSummary::error(QStringLiteral("ERR_NO_SHEET"), QStringLiteral("Create a Sheet-Metal body first."));
    if (!m_inputsValid || !m_previewOk) return ValidationSummary::error(QStringLiteral("ERR_SHEET_OP"), m_previewMsg);
    return ValidationSummary::ok();
}

bool SheetCutEtchNotchTool::isReadyToPreview() const { return m_previewOk; }

std::unique_ptr<QUndoCommand> SheetCutEtchNotchTool::commit()
{
    if (!m_session || !validate().valid) return nullptr;
    auto* part = m_session->activePart();
    const QJsonObject beforeJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    const int hostId = m_session->flangeIdFromChoice(part, m_hostFlangeChoice);
    bool ok = false;
    if (m_variant == Variant::NormalCut) {
        const int opId = m_session->recordPartOp(*part, SheetMetalCore::SheetOpKind::NormalCut, QStringLiteral("Normal-Cut%1").arg(part->operations.size() + 1));
        SheetMetalCore::NormalCutSpec spec;
        spec.hostFlangeId = hostId;
        spec.targetBendId = (m_modeIndex == 0 && !part->bendTree.empty()) ? part->bendTree.front().id : -1;
        spec.kind = (m_modeIndex == 1) ? SheetMetalCore::CutOpeningKind::Circle
                  : (m_modeIndex == 2) ? SheetMetalCore::CutOpeningKind::Slot : SheetMetalCore::CutOpeningKind::Polygon;
        spec.center2D = {m_centerXMm, m_centerYMm}; spec.lengthMm = m_dimAMm; spec.widthMm = m_dimBMm; spec.circleRadiusMm = 0.5 * m_dimAMm; spec.linkToThickness = m_flagA;
        ok = SheetMetalCore::SheetCutEtchNotchOps::applyNormalCut(*part, spec, opId).valid;
    } else if (m_variant == Variant::BendNotch) {
        const int opId = m_session->recordPartOp(*part, SheetMetalCore::SheetOpKind::BendNotch, QStringLiteral("Bend-Notch%1").arg(part->operations.size() + 1));
        SheetMetalCore::BendNotchSpec spec; spec.collectAllBends = m_flagA;
        spec.shape = static_cast<SheetMetalCore::BendNotchShape>(std::clamp(m_modeIndex, 0, 2));
        spec.widthMm = m_dimAMm; spec.depthMm = m_dimBMm; spec.radiusMm = 0.5 * m_dimAMm;
        ok = SheetMetalCore::SheetCutEtchNotchOps::applyBendNotch(*part, spec, opId).valid;
    } else if (m_variant == Variant::LaserEtch) {
        const int opId = m_session->recordPartOp(*part, SheetMetalCore::SheetOpKind::LaserEtch, QStringLiteral("Laser-Etch%1").arg(part->operations.size() + 1));
        SheetMetalCore::LaserEtchSpec spec; spec.hostFlangeId = hostId;
        spec.source = (m_modeIndex == 1) ? SheetMetalCore::LaserEtchSource::AutoWeldLocatorTicks : SheetMetalCore::LaserEtchSource::PartIdText;
        spec.text = part->name.isEmpty() ? m_etchText : part->name;
        spec.originLocal2D = {m_centerXMm, m_centerYMm}; spec.textHeightMm = m_dimAMm;
        ok = SheetMetalCore::SheetCutEtchNotchOps::applyLaserEtch(*part, spec, opId).valid;
    } else {
        SheetMetalCore::UnfoldFoldSpec spec; spec.fixedFlangeId = hostId; spec.collectAllBends = m_flagA;
        if (m_modeIndex == 2) { QString err; ok = SheetMetalCore::SheetCutEtchNotchOps::setNoBends(*part, !part->noBendsActive, &err); }
        else if (m_modeIndex == 0) { const int opId = m_session->recordPartOp(*part, SheetMetalCore::SheetOpKind::Unfold, QStringLiteral("Unfold")); ok = SheetMetalCore::SheetCutEtchNotchOps::applyUnfold(*part, spec, opId).valid; }
        else { const int opId = m_session->recordPartOp(*part, SheetMetalCore::SheetOpKind::Fold, QStringLiteral("Fold")); ok = SheetMetalCore::SheetCutEtchNotchOps::applyFold(*part, spec, opId).valid; }
    }
    if (!ok) return nullptr;
    m_session->refreshMetricsAndDfm();
    const QJsonObject afterJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    m_session->notifyAssemblyChanged();
    return m_session->makeSnapshotUndoCommand(descriptor().label, beforeJson, afterJson);
}

void SheetCutEtchNotchTool::onCancel() { m_previewShape = TopoDS_Shape(); m_previewEtchLines.clear(); }
QString SheetCutEtchNotchTool::liveMetricText() const { return m_previewMsg; }
DiagnosticSeverity SheetCutEtchNotchTool::liveMetricSeverity() const { return m_previewOk ? DiagnosticSeverity::Info : DiagnosticSeverity::Error; }
bool SheetCutEtchNotchTool::buildGhostPreview(SheetGhostPreviewData& out) const
{
    if (!m_previewOk) return false;
    if (!m_previewShape.IsNull()) out.primaryCyanShapes.push_back(m_previewShape);
    for (const auto& l : m_previewEtchLines) out.etchMagentaPolylines.push_back(l);
    return true;
}

} // namespace TubeCAD::App
