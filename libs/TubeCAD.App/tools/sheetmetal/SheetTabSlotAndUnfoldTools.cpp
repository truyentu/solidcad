// libs/TubeCAD.App/tools/sheetmetal/SheetTabSlotAndUnfoldTools.cpp
#include "SheetTabSlotAndUnfoldTools.h"

#include <TubeCAD/SheetMetalCore/SheetMetalCodec.h>
#include <TubeCAD/SheetMetalCore/SheetMetalDxfExporter.h>
#include <TubeCAD/TubeCore/ShopPackExporter.h>

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

namespace TubeCAD::App {

namespace {

const QStringList kTabModes = {QStringLiteral("Sheet-to-Sheet"), QStringLiteral("Sheet-to-Tube (UP-06)")};
const QStringList kSpacingModes = {QStringLiteral("Equal Spacing"), QStringLiteral("Spacing Length"), QStringLiteral("Center Align")};
const QStringList kPunchTypes = {QStringLiteral("Gooseneck Punch"), QStringLiteral("Straight Punch")};
const QStringList kExportFormats = {QStringLiteral("5-Layer DXF R12 (mm)"), QStringLiteral("Unified Shop Pack ZIP")};

} // namespace

// ============================================================================
// SheetTabAndSlotTool (INS-SW-11 F01 — Sheet-to-Sheet + Sheet-to-Tube UP-06)
// ============================================================================

SheetTabAndSlotTool::SheetTabAndSlotTool(std::shared_ptr<SheetToolSession> session)
    : m_session(std::move(session)) {}

CommandDescriptor SheetTabAndSlotTool::descriptor() const
{
    return {QStringLiteral("sheet.tab_and_slot"), QStringLiteral("Tab & Slot"),
            WorkflowTab::Solid3D, QStringLiteral("Corners & Cuts"), QStringLiteral("sm_tab_slot"),
            QString(), QStringLiteral("Self-jigging Tab & Slot: Sheet-to-Sheet & Sheet-to-Tube Round/SHS/RHS"), false};
}

PropertySchema SheetTabAndSlotTool::propertySchema() const
{
    PropertySchema s;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    s.addField(SegmentedToggleField{QStringLiteral("targetMode"), QStringLiteral("Receiver Target"), kTabModes, m_targetMode});
    s.addField(SegmentedToggleField{QStringLiteral("tabFlange"), QStringLiteral("Tab Flange"),
                                    m_session ? m_session->flangeChoiceLabels(part) : QStringList{QStringLiteral("Base Flange #0")},
                                    m_tabFlangeChoice});
    s.addField(SegmentedToggleField{QStringLiteral("edgeIndex"), QStringLiteral("Tab Edge"), {QStringLiteral("Edge 0"), QStringLiteral("Edge 1"), QStringLiteral("Edge 2"), QStringLiteral("Edge 3")}, m_edgeIndex});
    s.addField(SegmentedToggleField{QStringLiteral("spacingMode"), QStringLiteral("Spacing"), kSpacingModes, m_spacingMode});
    s.addField(NumericExprField{QStringLiteral("instanceCount"), QStringLiteral("Instances"), QString(), 1.0, 20.0, 1.0, static_cast<double>(m_instanceCount)});
    s.addField(NumericExprField{QStringLiteral("tabLengthMm"), QStringLiteral("Tab Length"), QStringLiteral("mm"), 4.0, 100.0, 1.0, m_tabLengthMm});
    s.addField(NumericExprField{QStringLiteral("tabHeightMm"), QStringLiteral("Tab Height"), QStringLiteral("mm"), 1.0, 25.0, 0.5, m_tabHeightMm});
    s.addField(NumericExprField{QStringLiteral("slotClearanceMm"), QStringLiteral("Laser Clearance"), QStringLiteral("mm"), 0.0, 1.0, 0.05, m_slotClearanceMm});
    s.addField(NumericExprField{QStringLiteral("tabChamferMm"), QStringLiteral("Lead-in Chamfer"), QStringLiteral("mm"), 0.0, 5.0, 0.5, m_tabChamferMm});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QString(), liveMetricSeverity(), liveMetricText()});
    return s;
}

void SheetTabAndSlotTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}
void SheetTabAndSlotTool::onEntityPicked(const PickHit& hit)
{
    if (hit.subEntityIndex >= 0 && hit.subEntityIndex < 4) m_edgeIndex = hit.subEntityIndex;
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SheetTabAndSlotTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = true;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    if (key == QLatin1String("targetMode")) m_targetMode = SheetToolSession::parseChoiceIndex(value, kTabModes);
    else if (key == QLatin1String("tabFlange") && m_session) m_tabFlangeChoice = SheetToolSession::parseChoiceIndex(value, m_session->flangeChoiceLabels(part));
    else if (key == QLatin1String("edgeIndex")) m_edgeIndex = SheetToolSession::parseChoiceIndex(value, {QStringLiteral("0"), QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3")});
    else if (key == QLatin1String("spacingMode")) m_spacingMode = SheetToolSession::parseChoiceIndex(value, kSpacingModes);
    else if (key == QLatin1String("instanceCount")) { m_instanceCount = std::max(1, static_cast<int>(std::llround(SheetToolSession::parseNumeric(value, QString(), ok)))); m_inputsValid = ok; }
    else if (key == QLatin1String("tabLengthMm")) { m_tabLengthMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("tabHeightMm")) { m_tabHeightMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("slotClearanceMm")) { m_slotClearanceMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("tabChamferMm")) { m_tabChamferMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

SheetMetalCore::SheetTabAndSlotSpec SheetTabAndSlotTool::buildSpec() const
{
    SheetMetalCore::SheetTabAndSlotSpec spec;
    const auto* part = m_session ? m_session->activePart() : nullptr;
    spec.tabFlangeId = m_session ? m_session->flangeIdFromChoice(part, m_tabFlangeChoice) : 0;
    spec.tabEdgeIndex = m_edgeIndex;
    spec.spacingMode = static_cast<SheetMetalCore::TabSpacingMode>(std::clamp(m_spacingMode, 0, 2));
    spec.instanceCount = m_instanceCount;
    spec.tabLengthMm = m_tabLengthMm;
    spec.tabHeightMm = m_tabHeightMm;
    spec.slotClearanceMm = m_slotClearanceMm;
    spec.tabChamferMm = m_tabChamferMm;
    return spec;
}

void SheetTabAndSlotTool::recomputePreview()
{
    m_previewResult = {};
    if (!m_session || !m_session->activePart()) {
        m_previewResult.errorCode = QStringLiteral("ERR_NO_SHEET");
        m_previewResult.errorMessage = QStringLiteral("Create a Sheet-Metal body first.");
        return;
    }
    SheetMetalCore::SheetMetalPart tabScratch = *m_session->activePart();
    if (m_targetMode == 1) {
        if (!m_session->tubeAssembly || m_session->tubeAssembly->members().empty()) {
            m_previewResult.errorCode = QStringLiteral("ERR_NO_TUBE");
            m_previewResult.errorMessage = QStringLiteral("Add a Tube member first for Sheet-to-Tube Tab & Slot.");
            return;
        }
        TubeCore::TubeFrameAssembly tubeScratch = *m_session->tubeAssembly;
        const int tubeId = tubeScratch.members().front().id;
        m_previewResult = SheetMetalCore::SheetTabAndSlotBridge::applySheetToTube(tabScratch, tubeScratch, tubeId, buildSpec(), 0);
    } else {
        SheetMetalCore::SheetMetalPart slotScratch =
            (m_session->assembly.parts().size() >= 2) ? m_session->assembly.parts().front() : tabScratch;
        if (slotScratch.id == tabScratch.id && m_session->assembly.parts().size() >= 2) {
            slotScratch = m_session->assembly.parts().back();
        }
        const int slotFlangeId = slotScratch.flangeTree.empty() ? 0 : slotScratch.flangeTree.front().id;
        m_previewResult = SheetMetalCore::SheetTabAndSlotBridge::applySheetToSheet(tabScratch, slotScratch, slotFlangeId, buildSpec(), 0);
    }
}

ValidationSummary SheetTabAndSlotTool::validate() const
{
    if (!m_session || !m_session->activePart()) return ValidationSummary::error(QStringLiteral("ERR_NO_SHEET"), QStringLiteral("Create a Sheet-Metal body first."));
    if (!m_inputsValid || !m_previewResult.valid) return ValidationSummary::error(m_previewResult.errorCode, m_previewResult.errorMessage);
    return ValidationSummary::ok();
}

bool SheetTabAndSlotTool::isReadyToPreview() const { return m_previewResult.valid && !m_previewResult.tabbedSheetShape.IsNull(); }

std::unique_ptr<QUndoCommand> SheetTabAndSlotTool::commit()
{
    if (!m_session || !validate().valid) return nullptr;
    auto* part = m_session->activePart();
    const QJsonObject beforeJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    const int opId = m_session->recordPartOp(*part, SheetMetalCore::SheetOpKind::TabAndSlot, QStringLiteral("Tab-Slot%1").arg(part->operations.size() + 1));
    SheetMetalCore::SheetTabAndSlotResult res;
    if (m_targetMode == 1 && m_session->tubeAssembly && !m_session->tubeAssembly->members().empty()) {
        res = SheetMetalCore::SheetTabAndSlotBridge::applySheetToTube(*part, *m_session->tubeAssembly, m_session->tubeAssembly->members().front().id, buildSpec(), opId);
    } else {
        SheetMetalCore::SheetMetalPart* slotPart = part;
        for (auto& p : m_session->assembly.parts()) { if (p.id != part->id) { slotPart = &p; break; } }
        const int slotFlangeId = slotPart->flangeTree.empty() ? 0 : slotPart->flangeTree.front().id;
        res = SheetMetalCore::SheetTabAndSlotBridge::applySheetToSheet(*part, *slotPart, slotFlangeId, buildSpec(), opId);
    }
    if (!res.valid) return nullptr;
    m_session->refreshMetricsAndDfm();
    const QJsonObject afterJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    m_session->notifyAssemblyChanged();
    return m_session->makeSnapshotUndoCommand(QStringLiteral("Tab & Slot"), beforeJson, afterJson);
}

void SheetTabAndSlotTool::onCancel() { m_previewResult = {}; }
QString SheetTabAndSlotTool::liveMetricText() const
{
    if (!m_previewResult.valid) return m_previewResult.errorMessage;
    return QStringLiteral("%1 Tabs (%2x%3 mm) | Slot %4x%5 mm (+%6 clear)")
        .arg(m_previewResult.createdTabCount)
        .arg(m_previewResult.measuredTabLengthMm, 0, 'f', 1).arg(m_previewResult.measuredTabHeightMm, 0, 'f', 1)
        .arg(m_previewResult.measuredSlotLengthMm, 0, 'f', 2).arg(m_previewResult.measuredSlotWidthMm, 0, 'f', 2)
        .arg(m_previewResult.minClearanceMm, 0, 'f', 2);
}
DiagnosticSeverity SheetTabAndSlotTool::liveMetricSeverity() const { return m_previewResult.valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Error; }
bool SheetTabAndSlotTool::buildGhostPreview(SheetGhostPreviewData& out) const
{
    if (!isReadyToPreview()) return false;
    out.primaryCyanShapes.push_back(m_previewResult.tabbedSheetShape);
    if (!m_previewResult.slottedReceiverShape.IsNull()) out.bendAmberShapes.push_back(m_previewResult.slottedReceiverShape);
    return true;
}

// ============================================================================
// SheetStepUnfoldTool (Convert to Sheet Metal, Recognize STEP UP-04, Rip/Insert Bends)
// ============================================================================

SheetStepUnfoldTool::SheetStepUnfoldTool(std::shared_ptr<SheetToolSession> session, Variant variant)
    : m_session(std::move(session)), m_variant(variant) {}

CommandDescriptor SheetStepUnfoldTool::descriptor() const
{
    if (m_variant == Variant::ConvertSolid) {
        return {QStringLiteral("sheet.convert_solid"), QStringLiteral("Convert Sheet Metal"),
                WorkflowTab::Solid3D, QStringLiteral("Base & Rules"), QStringLiteral("sm_convert"),
                QString(), QStringLiteral("Convert thin solid body into bendable sheet-metal part"), false};
    }
    if (m_variant == Variant::RipInsertBends) {
        return {QStringLiteral("sheet.rip_insert_bends"), QStringLiteral("Insert Bends / Rip"),
                WorkflowTab::Solid3D, QStringLiteral("Base & Rules"), QStringLiteral("sm_insert_rip"),
                QString(), QStringLiteral("Rip closed corners and insert cylindrical bend features"), false};
    }
    return {QStringLiteral("sheet.recognize_step"), QStringLiteral("Recognize STEP"),
            WorkflowTab::Solid3D, QStringLiteral("Base & Rules"), QStringLiteral("sm_recognize_step"),
            QString(), QStringLiteral("Geometry-First Recognize & Unfold external STEP solid"), false};
}

PropertySchema SheetStepUnfoldTool::propertySchema() const
{
    PropertySchema s;
    s.addField(NumericExprField{QStringLiteral("thicknessMm"), QStringLiteral("Target Thickness (T)"), QStringLiteral("mm"), 0.2, 25.0, 0.5, m_thicknessMm});
    s.addField(NumericExprField{QStringLiteral("insideRadiusMm"), QStringLiteral("Default Bend R"), QStringLiteral("mm"), 0.1, 50.0, 0.5, m_insideRadiusMm});
    s.addField(NumericExprField{QStringLiteral("ripGapMm"), QStringLiteral("Rip Corner Gap"), QStringLiteral("mm"), 0.05, 10.0, 0.1, m_ripGapMm});
    s.addField(CheckboxField{QStringLiteral("keepOriginal"), QStringLiteral("Keep Original Solid Body"), m_keepOriginal});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QString(), liveMetricSeverity(), liveMetricText()});
    return s;
}

void SheetStepUnfoldTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_variant == Variant::RecognizeStep && m_stepFilePath.isEmpty() && m_session && m_session->requestOpenPathCallback) {
        if (resolveSourceShape().IsNull()) {
            m_stepFilePath = m_session->requestOpenPathCallback(QStringLiteral("Select Sheet-Metal STEP File"), QStringLiteral("STEP Files (*.step *.stp)"));
        }
    }
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}
void SheetStepUnfoldTool::onEntityPicked(const PickHit&) {}

void SheetStepUnfoldTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = true;
    if (key == QLatin1String("thicknessMm")) { m_thicknessMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("insideRadiusMm")) { m_insideRadiusMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("ripGapMm")) { m_ripGapMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_inputsValid = ok; }
    else if (key == QLatin1String("keepOriginal")) m_keepOriginal = SheetToolSession::parseBool(value, m_keepOriginal);
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

TopoDS_Shape SheetStepUnfoldTool::resolveSourceShape() const
{
    if (m_session && m_session->partDocument && !m_session->partDocument->shape().IsNull()) {
        return m_session->partDocument->shape();
    }
    if (m_session && m_session->activePart() && !m_session->activePart()->foldedShape.IsNull()) {
        return m_session->activePart()->foldedShape;
    }
    return TopoDS_Shape();
}

void SheetStepUnfoldTool::recomputePreview()
{
    m_previewResult = {};
    SheetMetalCore::StepUnfoldOptions opts;
    if (m_session) opts.fallbackRule = m_session->assembly.ruleCatalog().activeRule();
    opts.fallbackRule.thicknessMm = m_thicknessMm;
    opts.fallbackRule.insideRadiusMm = m_insideRadiusMm;
    opts.ripGapMm = m_ripGapMm;
    opts.keepOriginalBody = m_keepOriginal;

    if (m_variant == Variant::RecognizeStep && !m_stepFilePath.isEmpty()) {
        m_previewResult = SheetMetalCore::BendGraphUnfolder::recognizeAndUnfoldStepFile(m_stepFilePath, opts);
        return;
    }
    const TopoDS_Shape src = resolveSourceShape();
    if (src.IsNull()) {
        m_previewResult.errorCode = QStringLiteral("ERR_NO_SOLID");
        m_previewResult.errorMessage = QStringLiteral("Import a STEP solid or create a thin solid body first.");
        return;
    }
    if (m_variant == Variant::ConvertSolid) {
        m_previewResult = SheetMetalCore::BendGraphUnfolder::convertSolidToSheetMetal(src, m_thicknessMm, m_insideRadiusMm, opts);
    } else if (m_variant == Variant::RipInsertBends) {
        m_previewResult = SheetMetalCore::BendGraphUnfolder::insertBends(src, opts);
    } else {
        m_previewResult = SheetMetalCore::BendGraphUnfolder::recognizeAndUnfoldShape(src, opts);
    }
}

ValidationSummary SheetStepUnfoldTool::validate() const
{
    if (!m_inputsValid || !m_previewResult.valid) {
        return ValidationSummary::error(
            m_previewResult.errorCode.isEmpty() ? QStringLiteral("ERR_UNFOLD") : m_previewResult.errorCode,
            m_previewResult.errorMessage.isEmpty() ? QStringLiteral("Cannot recognize constant-thickness sheet metal.") : m_previewResult.errorMessage);
    }
    return ValidationSummary::ok();
}

bool SheetStepUnfoldTool::isReadyToPreview() const { return m_previewResult.valid && !m_previewResult.recognizedPart.foldedShape.IsNull(); }

std::unique_ptr<QUndoCommand> SheetStepUnfoldTool::commit()
{
    if (!m_session || !validate().valid) return nullptr;
    const QJsonObject beforeJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    const QString name = !m_stepFilePath.isEmpty()
        ? QFileInfo(m_stepFilePath).baseName()
        : QStringLiteral("Converted_SM%1").arg(m_session->assembly.parts().size() + 1);
    const int newId = m_session->createPart(name, m_session->assembly.ruleCatalog().activeRule());
    if (auto* p = m_session->assembly.findPartById(newId)) {
        *p = m_previewResult.recognizedPart;
        p->id = newId;
        p->name = name;
        m_session->recordPartOp(*p, SheetMetalCore::SheetOpKind::ConvertOrStepUnfold, descriptor().label);
        m_session->activePartId = newId;
    }
    m_session->refreshMetricsAndDfm();
    const QJsonObject afterJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    m_session->notifyAssemblyChanged();
    return m_session->makeSnapshotUndoCommand(descriptor().label, beforeJson, afterJson);
}

void SheetStepUnfoldTool::onCancel() { m_previewResult = {}; }
QString SheetStepUnfoldTool::liveMetricText() const
{
    if (!m_previewResult.valid) return m_previewResult.errorMessage;
    return QStringLiteral("T=%1 mm | %2 Walls | %3 Bends | %4 Rips | Blank %5 x %6 mm")
        .arg(m_previewResult.detectedThicknessMm, 0, 'f', 2)
        .arg(m_previewResult.planarWallPairCount).arg(m_previewResult.cylindricalBendCount)
        .arg(m_previewResult.proposedRipCount)
        .arg(m_previewResult.blankLengthMm, 0, 'f', 1).arg(m_previewResult.blankWidthMm, 0, 'f', 1);
}
DiagnosticSeverity SheetStepUnfoldTool::liveMetricSeverity() const { return m_previewResult.valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Error; }
bool SheetStepUnfoldTool::buildGhostPreview(SheetGhostPreviewData& out) const
{
    if (!isReadyToPreview()) return false;
    out.primaryCyanShapes.push_back(m_previewResult.recognizedPart.foldedShape);
    return true;
}

// ============================================================================
// SheetEvaluateAndExportTool (Press-Brake DFM, 5-Layer DXF Pack, Fold Sim 0..100%)
// ============================================================================

SheetEvaluateAndExportTool::SheetEvaluateAndExportTool(std::shared_ptr<SheetToolSession> session, Variant variant)
    : m_session(std::move(session)), m_variant(variant) {}

CommandDescriptor SheetEvaluateAndExportTool::descriptor() const
{
    if (m_variant == Variant::PressBrakeDfm) {
        return {QStringLiteral("sheet.press_brake_dfm"), QStringLiteral("Press-Brake DFM Check"),
                WorkflowTab::Solid3D, QStringLiteral("Flat, DFM & Export"), QStringLiteral("sm_press_dfm"),
                QString(), QStringLiteral("4-Rule Live Press-Brake DFM: Self-Intersection, Min Flange, Hole/Slot-to-Bend & Relief"), false};
    }
    if (m_variant == Variant::DxfPackExport) {
        return {QStringLiteral("sheet.dxf_pack"), QStringLiteral("DXF 5-Layer Pack"),
                WorkflowTab::Solid3D, QStringLiteral("Flat, DFM & Export"), QStringLiteral("sm_dxf_pack"),
                QString(), QStringLiteral("Export 5-Layer DXF R12 (mm) + Bend_Tables.csv + Unified Shop Pack ZIP"), false};
    }
    return {QStringLiteral("sheet.fold_sim"), QStringLiteral("Fold Sim (0..100%)"),
            WorkflowTab::Solid3D, QStringLiteral("Flat, DFM & Export"), QStringLiteral("sm_fold_sim"),
            QString(), QStringLiteral("Live 0..100% Fold Sim & Press-Brake Punch Collision Advisory Pre-Check"), false};
}

PropertySchema SheetEvaluateAndExportTool::propertySchema() const
{
    PropertySchema s;
    if (m_variant == Variant::FoldSimulation) {
        s.addField(SliderField{QStringLiteral("foldProgressPct"), QStringLiteral("Fold % (0=Flat..100=3D)"), 0.0, 100.0, m_foldProgressPct});
        s.addField(SegmentedToggleField{QStringLiteral("punchType"), QStringLiteral("Punch Profile"), kPunchTypes, m_punchType});
    } else if (m_variant == Variant::DxfPackExport) {
        s.addField(SegmentedToggleField{QStringLiteral("exportFormat"), QStringLiteral("Export Target"), kExportFormats, m_exportFormat});
        s.addField(CheckboxField{QStringLiteral("forceExport"), QStringLiteral("Force Export on Self-Intersection"), m_forceExportOnSelfIntersect});
    }
    s.addField(LiveMetricBanner{QStringLiteral("status"), QString(), liveMetricSeverity(), liveMetricText()});
    return s;
}

void SheetEvaluateAndExportTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_session && m_variant == Variant::FoldSimulation) m_session->foldSimActive = true;
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}
void SheetEvaluateAndExportTool::onEntityPicked(const PickHit&) {}

void SheetEvaluateAndExportTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = true;
    if (key == QLatin1String("foldProgressPct")) {
        m_foldProgressPct = std::clamp(SheetToolSession::parseNumeric(value, QString(), ok), 0.0, 100.0);
        if (m_session) m_session->foldSimProgress01 = m_foldProgressPct / 100.0;
    } else if (key == QLatin1String("punchType")) {
        m_punchType = SheetToolSession::parseChoiceIndex(value, kPunchTypes);
    } else if (key == QLatin1String("exportFormat")) {
        m_exportFormat = SheetToolSession::parseChoiceIndex(value, kExportFormats);
    } else if (key == QLatin1String("forceExport")) {
        m_forceExportOnSelfIntersect = SheetToolSession::parseBool(value, m_forceExportOnSelfIntersect);
    }
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void SheetEvaluateAndExportTool::recomputePreview()
{
    m_previewOk = false; m_summaryText.clear(); m_foldFrame = {}; m_foldCollision = {}; m_dfmReport = {};
    if (!m_session || !m_session->activePart()) {
        m_summaryText = QStringLiteral("Create a Sheet-Metal body first.");
        return;
    }
    const auto& part = *m_session->activePart();
    m_dfmReport = SheetMetalCore::PressBrakeDfmEngine::analyze(part);
    if (m_variant == Variant::PressBrakeDfm) {
        m_previewOk = true;
        if (m_dfmReport.allClear) {
            m_summaryText = QStringLiteral("DFM: Brake OK | 0 Errors, 0 Warnings (V-Die V%1, Lmin=%2 mm)")
                .arg(static_cast<int>(std::llround(part.activeRule.vDieWidthMm)))
                .arg(part.activeRule.minFlangeLengthMm(), 0, 'f', 1);
        } else {
            m_summaryText = QStringLiteral("DFM Alert: %1 Error(s), %2 Warning(s) | %3")
                .arg(m_dfmReport.errorCount).arg(m_dfmReport.warningCount)
                .arg(m_dfmReport.violations.empty() ? QString() : m_dfmReport.violations.front().message);
        }
    } else if (m_variant == Variant::FoldSimulation) {
        m_foldFrame = SheetMetalCore::FoldSimulationEngine::simulateGlobalProgress(part, m_foldProgressPct / 100.0, true);
        m_foldCollision = SheetMetalCore::FoldSimulationEngine::checkSequentialPunchCollisions(
            part, m_punchType == 1 ? SheetMetalCore::PunchProfileType::Straight : SheetMetalCore::PunchProfileType::Gooseneck);
        m_previewOk = m_foldFrame.valid;
        m_summaryText = QStringLiteral("Fold %1% | Z=%2 mm | %3: %4")
            .arg(m_foldProgressPct, 0, 'f', 0)
            .arg(m_foldFrame.bboxHeightZMm, 0, 'f', 1)
            .arg(m_foldCollision.advisoryLabel)
            .arg(m_foldCollision.hasCollision ? QStringLiteral("Punch Collision Risk!") : QStringLiteral("Clear"));
    } else {
        SheetMetalCore::SheetMetalDxfOptions dxfOpts;
        dxfOpts.forceExportOnSelfIntersection = m_forceExportOnSelfIntersect;
        const auto dxf = SheetMetalCore::SheetMetalDxfExporter::exportPartToDxfBytes(part, dxfOpts);
        m_previewOk = dxf.ok;
        m_summaryText = dxf.ok
            ? QStringLiteral("Ready: 5-Layer DXF R12 (%1 outer, %2 inner, %3 bend-up, %4 bend-down, %5 etch)")
                  .arg(dxf.outerSegmentCount).arg(dxf.innerSegmentCount).arg(dxf.bendUpCount).arg(dxf.bendDownCount).arg(dxf.etchSegmentCount)
            : dxf.errorMessage;
    }
}

ValidationSummary SheetEvaluateAndExportTool::validate() const
{
    if (!m_session || !m_session->activePart()) return ValidationSummary::error(QStringLiteral("ERR_NO_SHEET"), QStringLiteral("Create a Sheet-Metal body first."));
    if (m_variant == Variant::DxfPackExport && !m_previewOk) {
        return ValidationSummary::error(QStringLiteral("ERR_DFM_BLOCK"), m_summaryText);
    }
    ValidationSummary s = ValidationSummary::ok();
    const auto sev = liveMetricSeverity();
    if (sev != DiagnosticSeverity::Info) s.addDiagnostic(sev, QStringLiteral("EVAL_WARN"), m_summaryText);
    return s;
}

bool SheetEvaluateAndExportTool::isReadyToPreview() const { return m_previewOk; }

std::unique_ptr<QUndoCommand> SheetEvaluateAndExportTool::commit()
{
    if (!m_session || !m_session->activePart()) return nullptr;
    if (m_variant == Variant::DxfPackExport) {
        const auto& part = *m_session->activePart();
        const QString base = part.name.isEmpty() ? QStringLiteral("SheetMetal1") : part.name;
        const bool isZip = (m_exportFormat == 1);
        QString outPath;
        if (m_session->requestSavePathCallback) {
            outPath = m_session->requestSavePathCallback(
                isZip ? (base + QStringLiteral("_ShopPack.zip")) : (base + QStringLiteral("_Flat.dxf")),
                isZip ? QStringLiteral("Shop Pack ZIP (*.zip)") : QStringLiteral("AutoCAD DXF R12 (*.dxf)"));
        } else {
            outPath = QDir::temp().filePath(isZip ? (base + QStringLiteral("_ShopPack.zip")) : (base + QStringLiteral("_Flat.dxf")));
        }
        if (outPath.isEmpty()) return nullptr;
        SheetMetalCore::SheetMetalDxfOptions dxfOpts;
        dxfOpts.forceExportOnSelfIntersection = m_forceExportOnSelfIntersect;
        if (isZip) {
            TubeCore::ShopPackExportOptions shopOpts;
            shopOpts.packName = QFileInfo(outPath).completeBaseName();
            shopOpts.createZipArchive = true;
            QStringList warns; QString err;
            SheetMetalCore::SheetMetalDxfExporter::appendAssemblyToShopPack(m_session->assembly, shopOpts, dxfOpts, &warns, &err);
            const auto res = TubeCore::ShopPackExporter::exportFabricationPack(
                m_session->partDocument.data(), m_session->tubeAssembly, QFileInfo(outPath).absolutePath(), shopOpts);
            m_session->lastStatusSummary = res.ok ? QStringLiteral("Exported Shop Pack: %1").arg(res.zipFilePath) : res.errorMessage;
        } else {
            const auto res = SheetMetalCore::SheetMetalDxfExporter::exportPartToDxfFile(part, outPath, dxfOpts);
            m_session->lastStatusSummary = res.ok ? QStringLiteral("Exported 5-Layer DXF: %1").arg(outPath) : res.errorMessage;
        }
    } else if (m_variant == Variant::FoldSimulation) {
        m_session->foldSimActive = false;
        m_session->foldSimProgress01 = 1.0;
    }
    m_session->notifyAssemblyChanged();
    return nullptr; // Non-mutating evaluation / export action
}

void SheetEvaluateAndExportTool::onCancel()
{
    if (m_session && m_variant == Variant::FoldSimulation) {
        m_session->foldSimActive = false;
        m_session->foldSimProgress01 = 1.0;
    }
}

QString SheetEvaluateAndExportTool::liveMetricText() const { return m_summaryText; }

DiagnosticSeverity SheetEvaluateAndExportTool::liveMetricSeverity() const
{
    if (!m_previewOk) return DiagnosticSeverity::Error;
    if (m_variant == Variant::PressBrakeDfm) {
        if (m_dfmReport.errorCount > 0) return DiagnosticSeverity::Error;
        if (m_dfmReport.warningCount > 0) return DiagnosticSeverity::Warning;
    }
    if (m_variant == Variant::FoldSimulation && m_foldCollision.hasCollision) return DiagnosticSeverity::Warning;
    return DiagnosticSeverity::Info;
}

bool SheetEvaluateAndExportTool::buildGhostPreview(SheetGhostPreviewData& out) const
{
    if (m_variant == Variant::FoldSimulation && m_foldFrame.valid && !m_foldFrame.previewShape.IsNull()) {
        out.primaryCyanShapes.push_back(m_foldFrame.previewShape);
        return true;
    }
    if (m_variant == Variant::PressBrakeDfm && !m_dfmReport.violations.empty()) {
        for (const auto& v : m_dfmReport.violations) {
            out.dfmMarkers.push_back({{v.location3D.x(), v.location3D.y(), v.location3D.z()},
                                      v.severity == SheetMetalCore::DfmSeverity::Error, v.code, v.message});
        }
        return true;
    }
    return false;
}

} // namespace TubeCAD::App
