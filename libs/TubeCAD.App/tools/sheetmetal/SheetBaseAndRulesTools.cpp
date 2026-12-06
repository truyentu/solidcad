// libs/TubeCAD.App/tools/sheetmetal/SheetBaseAndRulesTools.cpp
#include "SheetBaseAndRulesTools.h"

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/SheetMetalCore/BendMath.h>
#include <TubeCAD/SheetMetalCore/SheetMetalCodec.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::App {

namespace {

const QStringList kProfileSources = {
    QStringLiteral("Sketch / Open U-Contour (35+100+35)"),
    QStringLiteral("Closed Plate (120 x 80)"),
    QStringLiteral("Open L-Profile (60+60)")
};
const QStringList kDirectionModes = {
    QStringLiteral("Mid-Plane"),
    QStringLiteral("Blind"),
    QStringLiteral("Up to STL")
};
const QStringList kMaterialOptions = {
    QStringLiteral("SS400"),
    QStringLiteral("Inox 304"),
    QStringLiteral("Al 5052"),
    QStringLiteral("Custom")
};
const QStringList kAllowanceOptions = {
    QStringLiteral("K-Factor"),
    QStringLiteral("Bend Allowance"),
    QStringLiteral("Bend Deduction"),
    QStringLiteral("Bend Table CSV")
};
const QStringList kReliefOptions = {
    QStringLiteral("Obround (0.5T)"),
    QStringLiteral("Rectangular (0.5T)"),
    QStringLiteral("Tear"),
    QStringLiteral("Circular (1.0T)")
};

SheetMetalCore::AutoReliefShape reliefFromIndex(int idx)
{
    switch (idx) {
    case 0: return SheetMetalCore::AutoReliefShape::Obround;
    case 1: return SheetMetalCore::AutoReliefShape::Rectangular;
    case 2: return SheetMetalCore::AutoReliefShape::Tear;
    case 3: return SheetMetalCore::AutoReliefShape::Circular;
    default: return SheetMetalCore::AutoReliefShape::Obround;
    }
}

int indexFromRelief(SheetMetalCore::AutoReliefShape shape)
{
    switch (shape) {
    case SheetMetalCore::AutoReliefShape::Obround:     return 0;
    case SheetMetalCore::AutoReliefShape::Rectangular: return 1;
    case SheetMetalCore::AutoReliefShape::Tear:        return 2;
    case SheetMetalCore::AutoReliefShape::Circular:    return 3;
    }
    return 0;
}

} // namespace

// ============================================================================
// SheetBaseFlangeTool (INS-SW-09 F03)
// ============================================================================

SheetBaseFlangeTool::SheetBaseFlangeTool(std::shared_ptr<SheetToolSession> session)
    : m_session(std::move(session))
{
    refreshFromAssembly();
}

CommandDescriptor SheetBaseFlangeTool::descriptor() const
{
    return CommandDescriptor{
        QStringLiteral("sheet.base_flange"),
        QStringLiteral("Base Flange / Tab"),
        WorkflowTab::Solid3D,
        QStringLiteral("Base & Rules"),
        QStringLiteral("sm_base_flange"),
        QString(),
        QStringLiteral("Create Sheet-Metal Base Flange, Tab, or Open Contour Flange on Plane / STL FitPlane"),
        false
    };
}

PropertySchema SheetBaseFlangeTool::propertySchema() const
{
    PropertySchema schema;
    const QStringList presets = m_session ? m_session->rulePresetLabels()
                                          : QStringList{QStringLiteral("SS400 2.0mm V16")};
    schema.addField(SegmentedToggleField{QStringLiteral("rulePreset"), QStringLiteral("Shop Rule (UP-02)"), presets, m_ruleIndex});
    schema.addField(PickSlotField{QStringLiteral("profilePick"), QStringLiteral("Sketch / FitPlane (STL)"), 1u << 2, 0, 2, false});
    schema.addField(SegmentedToggleField{QStringLiteral("profileSource"), QStringLiteral("Profile Source"), kProfileSources, m_profileSourceIndex});
    schema.addField(SegmentedToggleField{QStringLiteral("directionMode"), QStringLiteral("Direction 1"), kDirectionModes, m_directionMode});
    schema.addField(NumericExprField{QStringLiteral("extrudeDepthMm"), QStringLiteral("Extrude Depth (D1)"), QStringLiteral("mm"), 5.0, 2000.0, 5.0, m_extrudeDepthMm});
    schema.addField(NumericExprField{QStringLiteral("thicknessMm"), QStringLiteral("Thickness (T)"), QStringLiteral("mm"), 0.2, 25.0, 0.5, m_thicknessMm});
    schema.addField(NumericExprField{QStringLiteral("insideRadiusMm"), QStringLiteral("Inside Radius (R)"), QStringLiteral("mm"), 0.1, 50.0, 0.5, m_insideRadiusMm});
    schema.addField(CheckboxField{QStringLiteral("reverseThickness"), QStringLiteral("Reverse Thickness Side"), m_reverseThickness});
    schema.addField(CheckboxField{QStringLiteral("overrideLocal"), QStringLiteral("Override Local K-Factor / Relief"), m_overrideLocal});
    schema.addField(NumericExprField{QStringLiteral("localKFactor"), QStringLiteral("Local K-Factor"), QString(), 0.05, 0.95, 0.01, m_localKFactor});
    schema.addField(LiveMetricBanner{QStringLiteral("status"), QString(), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void SheetBaseFlangeTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    refreshFromAssembly();
    recomputePreview();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Base Flange / Tab: Select Sketch or FitPlane STL | Rule %1")
                                .arg(effectiveRule().name));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void SheetBaseFlangeTool::onEntityPicked(const PickHit& hit)
{
    if (hit.entityId > 0) {
        m_selectedSketchId = hit.entityId;
        if (!hit.label.isEmpty()) m_hostRefName = hit.label;
    }
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void SheetBaseFlangeTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("rulePreset") && m_session) {
        m_ruleIndex = SheetToolSession::parseChoiceIndex(value, m_session->rulePresetLabels());
        const QString rid = m_session->ruleIdAt(m_ruleIndex);
        if (const auto* r = m_session->assembly.ruleCatalog().findById(rid)) {
            m_thicknessMm = r->thicknessMm;
            m_insideRadiusMm = r->insideRadiusMm;
            m_localKFactor = r->kFactor;
        }
    } else if (key == QLatin1String("profileSource")) {
        m_profileSourceIndex = SheetToolSession::parseChoiceIndex(value, kProfileSources);
    } else if (key == QLatin1String("directionMode")) {
        m_directionMode = SheetToolSession::parseChoiceIndex(value, kDirectionModes);
    } else if (key == QLatin1String("extrudeDepthMm")) {
        m_extrudeDepthMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), m_depthValid);
    } else if (key == QLatin1String("thicknessMm")) {
        m_thicknessMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), m_thickValid);
    } else if (key == QLatin1String("insideRadiusMm")) {
        m_insideRadiusMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), m_radValid);
    } else if (key == QLatin1String("reverseThickness")) {
        m_reverseThickness = SheetToolSession::parseBool(value, m_reverseThickness);
    } else if (key == QLatin1String("overrideLocal")) {
        m_overrideLocal = SheetToolSession::parseBool(value, m_overrideLocal);
    } else if (key == QLatin1String("localKFactor")) {
        m_localKFactor = SheetToolSession::parseNumeric(value, QString(), m_kValid);
    }
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

SheetMetalCore::ShopRuleSpec SheetBaseFlangeTool::effectiveRule() const
{
    SheetMetalCore::ShopRuleSpec rule;
    if (m_session) {
        const QString rid = m_session->ruleIdAt(m_ruleIndex);
        if (const auto* found = m_session->assembly.ruleCatalog().findById(rid)) {
            rule = *found;
        } else {
            rule = m_session->assembly.ruleCatalog().activeRule();
        }
    }
    rule.thicknessMm = m_thicknessMm;
    rule.insideRadiusMm = m_insideRadiusMm;
    if (m_overrideLocal) rule.kFactor = m_localKFactor;
    return rule;
}

SheetMetalCore::BaseFlangeSpec SheetBaseFlangeTool::buildSpec() const
{
    SheetMetalCore::BaseFlangeSpec spec;
    spec.hostPlane = Geometry::Plane::XY();
    spec.hostReferenceName = m_hostRefName;
    spec.midPlane = (m_directionMode == 0);
    spec.extrudeDepth1Mm = m_extrudeDepthMm;
    spec.reverseThicknessSide = m_reverseThickness;
    if (m_overrideLocal) {
        spec.localOverride.kFactor = m_localKFactor;
        spec.localOverride.insideRadiusMm = m_insideRadiusMm;
    }

    // Use real PartDocument Sketch when profileSource == 0 and a sketch exists
    if (m_profileSourceIndex == 0 && m_session && m_session->partDocument) {
        const auto sketches = m_session->partDocument->sketches();
        const Model::Sketch* targetSketch = nullptr;
        if (m_selectedSketchId > 0) targetSketch = m_session->partDocument->sketch(m_selectedSketchId);
        if (!targetSketch && !sketches.empty()) targetSketch = sketches.back();
        if (targetSketch) {
            SheetMetalCore::BaseFlangeSpec extracted;
            QString err;
            if (SheetMetalCore::BaseFlangeBuilder::extractSpecFromSketch(*targetSketch, extracted, &err)) {
                extracted.midPlane = spec.midPlane;
                extracted.extrudeDepth1Mm = spec.extrudeDepth1Mm;
                extracted.reverseThicknessSide = spec.reverseThicknessSide;
                extracted.localOverride = spec.localOverride;
                return extracted;
            }
        }
    }

    if (m_profileSourceIndex == 1) {
        spec.isOpenContour = false;
        spec.closedLoops2D = {{{0.0, 0.0}, {120.0, 0.0}, {120.0, 80.0}, {0.0, 80.0}}};
    } else if (m_profileSourceIndex == 2) {
        spec.isOpenContour = true;
        spec.openPolyline2D = {{0.0, 60.0}, {0.0, 0.0}, {60.0, 0.0}};
    } else {
        // Default INS-SW-09 U-profile: 35 + 100 + 35 mm on FitPlane1
        spec.isOpenContour = true;
        spec.openPolyline2D = {{-50.0, 35.0}, {-50.0, 0.0}, {50.0, 0.0}, {50.0, 35.0}};
    }
    return spec;
}

void SheetBaseFlangeTool::recomputePreview()
{
    const auto rule = effectiveRule();
    const auto rv = SheetMetalCore::ShopRuleCatalog::validateRule(rule);
    if (!rv.valid || !m_depthValid || m_extrudeDepthMm < 1.0) {
        m_previewResult = {};
        m_previewResult.errorCode = rv.valid ? QStringLiteral("ERR_DEPTH") : rv.errorCode;
        m_previewResult.errorMessage = rv.valid ? QStringLiteral("Extrude depth must be >= 1.0 mm.") : rv.message;
        return;
    }
    m_previewResult = SheetMetalCore::BaseFlangeBuilder::build(buildSpec(), rule, 1);
}

ValidationSummary SheetBaseFlangeTool::validate() const
{
    if (!m_depthValid || m_extrudeDepthMm < 1.0) {
        return ValidationSummary::error(QStringLiteral("ERR_DEPTH"), QStringLiteral("Extrude Depth (D1) must be >= 1.0 mm."));
    }
    if (!m_thickValid || !m_radValid || !m_kValid) {
        return ValidationSummary::error(QStringLiteral("ERR_RULE"), QStringLiteral("Check Thickness, Radius, and K-Factor values."));
    }
    const auto rv = SheetMetalCore::ShopRuleCatalog::validateRule(effectiveRule());
    if (!rv.valid) return ValidationSummary::error(rv.errorCode, rv.message);
    if (!m_previewResult.valid) {
        return ValidationSummary::error(
            m_previewResult.errorCode.isEmpty() ? QStringLiteral("ERR_BASE_FLANGE") : m_previewResult.errorCode,
            m_previewResult.errorMessage.isEmpty() ? QStringLiteral("Base Flange geometry is invalid.") : m_previewResult.errorMessage);
    }
    return ValidationSummary::ok();
}

bool SheetBaseFlangeTool::isReadyToPreview() const
{
    return m_previewResult.valid && !m_previewResult.foldedShape.IsNull();
}

std::unique_ptr<QUndoCommand> SheetBaseFlangeTool::commit()
{
    if (!m_session || !validate().valid) return nullptr;
    const QJsonObject beforeJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    const auto rule = effectiveRule();
    m_session->assembly.ruleCatalog().addOrUpdateRule(rule);
    m_session->assembly.ruleCatalog().setActiveRuleId(rule.id);

    const QString partName = QStringLiteral("Bracket_SM%1").arg(m_session->assembly.parts().size() + 1);
    const int newPartId = m_session->createPart(partName, rule);
    if (auto* part = m_session->assembly.findPartById(newPartId)) {
        const auto spec = buildSpec();
        const QString opName = spec.isOpenContour ? QStringLiteral("Base-Flange1 (Contour)")
                                                  : QStringLiteral("Base-Flange1");
        const int opId = m_session->recordPartOp(*part, SheetMetalCore::SheetOpKind::BaseFlange, opName, spec);
        const auto built = SheetMetalCore::BaseFlangeBuilder::build(spec, rule, opId);
        if (!built.valid) {
            m_session->assembly.removePartById(newPartId);
            return nullptr;
        }
        part->activeRule = rule;
        part->foldedShape = built.foldedShape;
        part->bendTree = built.bendNodes;
        part->flangeTree = built.flangeTree;
        part->flatMetrics = built.flatMetrics;
        m_session->activePartId = newPartId;
    }
    m_session->refreshMetricsAndDfm();
    const QJsonObject afterJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    m_session->notifyAssemblyChanged();
    return m_session->makeSnapshotUndoCommand(QStringLiteral("Base Flange / Tab"), beforeJson, afterJson);
}

void SheetBaseFlangeTool::onCancel()
{
    m_previewResult = {};
}

QString SheetBaseFlangeTool::liveMetricText() const
{
    const auto rule = effectiveRule();
    const auto ba = SheetMetalCore::BendMath::computeWithRule(rule, 90.0);
    if (!m_previewResult.valid) {
        return m_previewResult.errorMessage.isEmpty() ? QStringLiteral("Select valid profile") : m_previewResult.errorMessage;
    }
    const int nb = static_cast<int>(m_previewResult.bendNodes.size());
    if (nb > 0) {
        return QStringLiteral("Open Contour -> %1 Bends (BA=%2 mm) | Blank %3 x %4 mm | Min Flange >= %5 mm OK")
            .arg(nb)
            .arg(ba.bendAllowanceMm, 0, 'f', 2)
            .arg(m_previewResult.flatMetrics.developedLengthMm, 0, 'f', 1)
            .arg(m_previewResult.flatMetrics.developedWidthMm, 0, 'f', 1)
            .arg(rule.minFlangeLengthMm(), 0, 'f', 1);
    }
    return QStringLiteral("Closed Base Flange | T=%1 mm | Blank %2 x %3 mm")
        .arg(rule.thicknessMm, 0, 'f', 2)
        .arg(m_previewResult.flatMetrics.developedLengthMm, 0, 'f', 1)
        .arg(m_previewResult.flatMetrics.developedWidthMm, 0, 'f', 1);
}

DiagnosticSeverity SheetBaseFlangeTool::liveMetricSeverity() const
{
    return m_previewResult.valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

std::vector<std::pair<QString, PropertyValue>> SheetBaseFlangeTool::syncedCardProperties() const
{
    return {
        {QStringLiteral("rulePreset"), m_ruleIndex},
        {QStringLiteral("thicknessMm"), m_thicknessMm},
        {QStringLiteral("insideRadiusMm"), m_insideRadiusMm},
        {QStringLiteral("localKFactor"), m_localKFactor}
    };
}

void SheetBaseFlangeTool::refreshFromAssembly()
{
    if (!m_session) return;
    m_ruleIndex = m_session->activeRuleIndex();
    const auto& r = m_session->assembly.ruleCatalog().activeRule();
    m_thicknessMm = r.thicknessMm;
    m_insideRadiusMm = r.insideRadiusMm;
    m_localKFactor = r.kFactor;
    recomputePreview();
}

bool SheetBaseFlangeTool::buildGhostPreview(SheetGhostPreviewData& out) const
{
    if (!isReadyToPreview()) return false;
    out.primaryCyanShapes.push_back(m_previewResult.foldedShape);
    return true;
}

} // namespace TubeCAD::App
