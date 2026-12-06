// libs/TubeCAD.App/tools/sheetmetal/SheetShopRulesTool.cpp
#include "SheetBaseAndRulesTools.h"

#include <TubeCAD/SheetMetalCore/BendMath.h>
#include <TubeCAD/SheetMetalCore/SheetMetalCodec.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::App {

namespace {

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

SheetShopRulesTool::SheetShopRulesTool(std::shared_ptr<SheetToolSession> session)
    : m_session(std::move(session))
{
    refreshFromAssembly();
}

CommandDescriptor SheetShopRulesTool::descriptor() const
{
    return CommandDescriptor{
        QStringLiteral("sheet.shop_rules"),
        QStringLiteral("Shop Sheet Rules"),
        WorkflowTab::Solid3D,
        QStringLiteral("Base & Rules"),
        QStringLiteral("sm_shop_rules"),
        QString(),
        QStringLiteral("Unified VN Shop Rules: Material, T, Inside R, V-Die, K-Factor/BA/BD & Auto-Relief (UP-02)"),
        false
    };
}

PropertySchema SheetShopRulesTool::propertySchema() const
{
    PropertySchema schema;
    const QStringList presets = m_session ? m_session->rulePresetLabels()
                                          : QStringList{QStringLiteral("SS400 2.0mm V16")};
    schema.addField(SegmentedToggleField{QStringLiteral("preset"), QStringLiteral("Active Preset"), presets, m_presetIndex});
    schema.addField(SegmentedToggleField{QStringLiteral("material"), QStringLiteral("Material"), kMaterialOptions, m_materialIndex});
    schema.addField(NumericExprField{QStringLiteral("thicknessMm"), QStringLiteral("Thickness (T)"), QStringLiteral("mm"), 0.2, 25.0, 0.5, m_thicknessMm});
    schema.addField(NumericExprField{QStringLiteral("insideRadiusMm"), QStringLiteral("Inside Radius (R)"), QStringLiteral("mm"), 0.1, 50.0, 0.5, m_insideRadiusMm});
    schema.addField(NumericExprField{QStringLiteral("vDieWidthMm"), QStringLiteral("Press-Brake V-Die"), QStringLiteral("mm"), 4.0, 120.0, 2.0, m_vDieWidthMm});
    schema.addField(SegmentedToggleField{QStringLiteral("allowanceMethod"), QStringLiteral("Allowance Method"), kAllowanceOptions, m_allowanceMethodIndex});
    schema.addField(NumericExprField{QStringLiteral("kFactor"), QStringLiteral("K-Factor (t / T)"), QString(), 0.05, 0.95, 0.01, m_kFactor});
    schema.addField(SegmentedToggleField{QStringLiteral("reliefShape"), QStringLiteral("Auto-Relief Shape"), kReliefOptions, m_reliefShapeIndex});
    schema.addField(NumericExprField{QStringLiteral("cornerGapMm"), QStringLiteral("Default Corner Gap"), QStringLiteral("mm"), 0.05, 10.0, 0.1, m_cornerGapMm});
    schema.addField(CheckboxField{QStringLiteral("syncAllBends"), QStringLiteral("Sync All Bends (Keep Local Overrides)"), m_syncAllBends});
    schema.addField(LiveMetricBanner{QStringLiteral("status"), QString(), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void SheetShopRulesTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    refreshFromAssembly();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Shop Sheet-Metal Rules (UP-02): 1-Click Material + T + Inside R + K-Factor + V-Die"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SheetShopRulesTool::onEntityPicked(const PickHit&) {}

void SheetShopRulesTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = true;
    if (key == QLatin1String("preset") && m_session) {
        m_presetIndex = SheetToolSession::parseChoiceIndex(value, m_session->rulePresetLabels());
        const QString rid = m_session->ruleIdAt(m_presetIndex);
        if (const auto* r = m_session->assembly.ruleCatalog().findById(rid)) loadFromRule(*r);
    } else if (key == QLatin1String("material")) {
        m_materialIndex = SheetToolSession::parseChoiceIndex(value, kMaterialOptions);
        if (m_materialIndex == 0) { m_kFactor = 0.42; }
        else if (m_materialIndex == 1) { m_kFactor = 0.44; m_insideRadiusMm = std::max(m_insideRadiusMm, 1.25 * m_thicknessMm); }
        else if (m_materialIndex == 2) { m_kFactor = 0.38; }
    } else if (key == QLatin1String("thicknessMm")) {
        m_thicknessMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        m_inputsValid = ok;
    } else if (key == QLatin1String("insideRadiusMm")) {
        m_insideRadiusMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        m_inputsValid = ok;
    } else if (key == QLatin1String("vDieWidthMm")) {
        m_vDieWidthMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        m_inputsValid = ok;
    } else if (key == QLatin1String("allowanceMethod")) {
        m_allowanceMethodIndex = SheetToolSession::parseChoiceIndex(value, kAllowanceOptions);
    } else if (key == QLatin1String("kFactor")) {
        m_kFactor = SheetToolSession::parseNumeric(value, QString(), ok);
        m_inputsValid = ok;
    } else if (key == QLatin1String("reliefShape")) {
        m_reliefShapeIndex = SheetToolSession::parseChoiceIndex(value, kReliefOptions);
    } else if (key == QLatin1String("cornerGapMm")) {
        m_cornerGapMm = SheetToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        m_inputsValid = ok;
    } else if (key == QLatin1String("syncAllBends")) {
        m_syncAllBends = SheetToolSession::parseBool(value, m_syncAllBends);
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SheetShopRulesTool::loadFromRule(const SheetMetalCore::ShopRuleSpec& r)
{
    m_thicknessMm = r.thicknessMm;
    m_insideRadiusMm = r.insideRadiusMm;
    m_vDieWidthMm = r.vDieWidthMm;
    m_kFactor = r.kFactor;
    m_allowanceMethodIndex = static_cast<int>(r.allowanceMethod);
    m_reliefShapeIndex = indexFromRelief(r.reliefShape);
    m_cornerGapMm = r.defaultCornerGapMm;
    m_syncAllBends = r.syncAllBendsKeepOverrides;
    if (r.material.contains(QLatin1String("Inox"), Qt::CaseInsensitive) || r.material.contains(QLatin1String("304"))) {
        m_materialIndex = 1;
    } else if (r.material.contains(QLatin1String("Al"), Qt::CaseInsensitive) || r.material.contains(QLatin1String("5052"))) {
        m_materialIndex = 2;
    } else if (r.material.contains(QLatin1String("SS400"), Qt::CaseInsensitive)) {
        m_materialIndex = 0;
    } else {
        m_materialIndex = 3;
    }
    m_inputsValid = true;
}

SheetMetalCore::ShopRuleSpec SheetShopRulesTool::buildRuleSpec() const
{
    SheetMetalCore::ShopRuleSpec r;
    if (m_session) {
        const QString rid = m_session->ruleIdAt(m_presetIndex);
        if (const auto* found = m_session->assembly.ruleCatalog().findById(rid)) r = *found;
    }
    r.material = kMaterialOptions.value(m_materialIndex, QStringLiteral("SS400"));
    r.thicknessMm = m_thicknessMm;
    r.insideRadiusMm = m_insideRadiusMm;
    r.vDieWidthMm = m_vDieWidthMm;
    r.allowanceMethod = static_cast<SheetMetalCore::BendAllowanceMethod>(std::clamp(m_allowanceMethodIndex, 0, 3));
    r.kFactor = m_kFactor;
    r.reliefShape = reliefFromIndex(m_reliefShapeIndex);
    r.reliefRatio = (r.reliefShape == SheetMetalCore::AutoReliefShape::Circular) ? 1.0 : 0.5;
    r.defaultCornerGapMm = m_cornerGapMm;
    r.syncAllBendsKeepOverrides = m_syncAllBends;
    r.name = QStringLiteral("%1 %2mm V%3").arg(r.material).arg(r.thicknessMm, 0, 'f', 1).arg(static_cast<int>(std::llround(r.vDieWidthMm)));
    return r;
}

ValidationSummary SheetShopRulesTool::validate() const
{
    if (!m_inputsValid) {
        return ValidationSummary::error(QStringLiteral("ERR_INPUT"), QStringLiteral("Invalid numeric rule parameter."));
    }
    const auto rule = buildRuleSpec();
    const auto rv = SheetMetalCore::ShopRuleCatalog::validateRule(rule);
    if (!rv.valid) return ValidationSummary::error(rv.errorCode, rv.message);
    ValidationSummary s = ValidationSummary::ok();
    if (rule.vDieWidthMm < 6.0 * rule.thicknessMm) {
        s.addDiagnostic(DiagnosticSeverity::Warning, QStringLiteral("WARN_VDIE"),
                        QStringLiteral("V-Die (%1 mm) < 6T (%2 mm) - check press-brake tonnage.")
                            .arg(rule.vDieWidthMm, 0, 'f', 1).arg(6.0 * rule.thicknessMm, 0, 'f', 1));
    }
    return s;
}

bool SheetShopRulesTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SheetShopRulesTool::commit()
{
    if (!m_session || !validate().valid) return nullptr;
    const QJsonObject beforeJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    const auto rule = buildRuleSpec();
    m_session->assembly.ruleCatalog().addOrUpdateRule(rule);
    m_session->assembly.ruleCatalog().setActiveRuleId(rule.id);

    if (auto* part = m_session->activePart()) {
        SheetMetalCore::RuleValidationResult rv;
        part->applyShopRule(rule, m_syncAllBends, &rv);
        if (part->operations.size() == 1 && part->operations[0].baseFlange.has_value()) {
            const auto built = SheetMetalCore::BaseFlangeBuilder::build(*part->operations[0].baseFlange, rule, part->operations[0].id);
            if (built.valid) {
                part->foldedShape = built.foldedShape;
                part->bendTree = built.bendNodes;
                part->flangeTree = built.flangeTree;
                part->flatMetrics = built.flatMetrics;
            }
        }
    }
    m_session->refreshMetricsAndDfm();
    const QJsonObject afterJson = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_session->assembly);
    m_session->notifyAssemblyChanged();
    return m_session->makeSnapshotUndoCommand(QStringLiteral("Apply Shop Rule %1").arg(rule.name), beforeJson, afterJson);
}

void SheetShopRulesTool::onCancel() {}

QString SheetShopRulesTool::liveMetricText() const
{
    const auto rule = buildRuleSpec();
    const auto ba = SheetMetalCore::BendMath::computeWithRule(rule, 90.0);
    if (!ba.valid) return QStringLiteral("Invalid rule parameters (check T, R, K).");
    return QStringLiteral("90 deg: BA=%1 | OSSB=%2 | BD=%3 mm | Lmin=%4 mm")
        .arg(ba.bendAllowanceMm, 0, 'f', 3)
        .arg(ba.outsideSetbackMm, 0, 'f', 3)
        .arg(ba.bendDeductionMm, 0, 'f', 3)
        .arg(rule.minFlangeLengthMm(), 0, 'f', 1);
}

DiagnosticSeverity SheetShopRulesTool::liveMetricSeverity() const
{
    const auto rule = buildRuleSpec();
    if (!SheetMetalCore::ShopRuleCatalog::validateRule(rule).valid) return DiagnosticSeverity::Error;
    if (rule.vDieWidthMm < 6.0 * rule.thicknessMm) return DiagnosticSeverity::Warning;
    return DiagnosticSeverity::Info;
}

std::vector<std::pair<QString, PropertyValue>> SheetShopRulesTool::syncedCardProperties() const
{
    return {
        {QStringLiteral("material"), m_materialIndex},
        {QStringLiteral("thicknessMm"), m_thicknessMm},
        {QStringLiteral("insideRadiusMm"), m_insideRadiusMm},
        {QStringLiteral("vDieWidthMm"), m_vDieWidthMm},
        {QStringLiteral("kFactor"), m_kFactor},
        {QStringLiteral("reliefShape"), m_reliefShapeIndex},
        {QStringLiteral("cornerGapMm"), m_cornerGapMm}
    };
}

void SheetShopRulesTool::refreshFromAssembly()
{
    if (!m_session) return;
    m_presetIndex = m_session->activeRuleIndex();
    const auto* part = m_session->activePart();
    loadFromRule(part ? part->activeRule : m_session->assembly.ruleCatalog().activeRule());
}

} // namespace TubeCAD::App
