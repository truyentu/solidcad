// libs/TubeCAD.SheetMetalCore/src/ShopRuleCatalog.cpp
// Layer 2 Unified Shop Sheet-Metal Rules (UP-02) & Gauge CSV loader (ZERO VTK/QtGui/QtWidgets).
#include <TubeCAD/SheetMetalCore/ShopRuleCatalog.h>

#include <QStringList>

#include <algorithm>
#include <cmath>

namespace TubeCAD::SheetMetalCore {

namespace {

bool isFinitePositive(double v) noexcept {
    return std::isfinite(v) && v > 0.0;
}

RuleValidationResult makeRuleError(const QString& field, const QString& msg) {
    RuleValidationResult res;
    res.valid = false;
    res.errorCode = QStringLiteral("ERR_INVALID_SM_RULE");
    res.fieldName = field;
    res.message = msg;
    return res;
}

ShopRuleSpec makePreset(const char* id,
                        const char* name,
                        const char* material,
                        double t,
                        double r,
                        double vDie,
                        double k,
                        AutoReliefShape relief,
                        double reliefRatio) {
    ShopRuleSpec s;
    s.id = QString::fromLatin1(id);
    s.name = QString::fromLatin1(name);
    s.material = QString::fromLatin1(material);
    s.thicknessMm = t;
    s.insideRadiusMm = r;
    s.vDieWidthMm = vDie;
    s.allowanceMethod = BendAllowanceMethod::KFactor;
    s.kFactor = k;
    s.reliefShape = relief;
    s.reliefRatio = reliefRatio;
    s.defaultCornerGapMm = 0.50;
    s.syncAllBendsKeepOverrides = true;
    return s;
}

} // namespace

ShopRuleCatalog::ShopRuleCatalog() {
    m_rules.reserve(6);
    m_rules.push_back(makePreset("SS400-1.5-V12", "SS400 1.5mm V12", "SS400 Steel",
                                 1.50, 1.50, 12.0, 0.40, AutoReliefShape::Obround, 0.5));
    m_rules.push_back(makePreset("SS400-2.0-V16", "SS400 2.0mm V16", "SS400 Steel",
                                 2.00, 2.00, 16.0, 0.42, AutoReliefShape::Obround, 0.5));
    m_rules.push_back(makePreset("SS400-3.0-V24", "SS400 3.0mm V24", "SS400 Steel",
                                 3.00, 3.00, 24.0, 0.43, AutoReliefShape::Obround, 0.5));
    m_rules.push_back(makePreset("SUS304-2.0-V16", "Inox 304 2.0mm V16", "Inox 304",
                                 2.00, 2.50, 16.0, 0.44, AutoReliefShape::Rectangular, 0.5));
    m_rules.push_back(makePreset("AL5052-2.0-V16", "Al 5052 2.0mm V16", "Al 5052-H32",
                                 2.00, 2.00, 16.0, 0.38, AutoReliefShape::Circular, 1.0));
    m_rules.push_back(makePreset("SS400-5.0-V40", "SS400 5.0mm V40", "SS400 Plate",
                                 5.00, 6.00, 40.0, 0.45, AutoReliefShape::Obround, 0.5));
    m_activeRuleId = QStringLiteral("SS400-2.0-V16");
}

ShopRuleCatalog ShopRuleCatalog::createDefaultVnShopCatalog() {
    return ShopRuleCatalog{};
}

RuleValidationResult ShopRuleCatalog::validateRule(const ShopRuleSpec& rule) {
    if (rule.id.trimmed().isEmpty()) {
        return makeRuleError(QStringLiteral("id"), QStringLiteral("Rule id must not be empty"));
    }
    if (!isFinitePositive(rule.thicknessMm) || rule.thicknessMm > 50.0) {
        return makeRuleError(QStringLiteral("thicknessMm"),
                             QStringLiteral("Thickness T must be finite in (0, 50] mm"));
    }
    if (!isFinitePositive(rule.insideRadiusMm) || rule.insideRadiusMm > 500.0) {
        return makeRuleError(QStringLiteral("insideRadiusMm"),
                             QStringLiteral("Inside bend radius R must be finite in (0, 500] mm"));
    }
    if (!isFinitePositive(rule.vDieWidthMm) || rule.vDieWidthMm > 500.0) {
        return makeRuleError(QStringLiteral("vDieWidthMm"),
                             QStringLiteral("Press-brake V-Die width must be finite in (0, 500] mm"));
    }
    if (!std::isfinite(rule.kFactor) || rule.kFactor <= 0.0 || rule.kFactor >= 1.0) {
        return makeRuleError(QStringLiteral("kFactor"),
                             QStringLiteral("K-Factor must be finite and strictly within (0, 1)"));
    }
    if (rule.allowanceMethod == BendAllowanceMethod::BendAllowance &&
        (!std::isfinite(rule.fixedBendAllowanceMm) || rule.fixedBendAllowanceMm < 0.0)) {
        return makeRuleError(QStringLiteral("fixedBendAllowanceMm"),
                             QStringLiteral("Fixed Bend Allowance must be finite and >= 0"));
    }
    if (rule.allowanceMethod == BendAllowanceMethod::BendDeduction &&
        (!std::isfinite(rule.fixedBendDeductionMm) || rule.fixedBendDeductionMm < 0.0)) {
        return makeRuleError(QStringLiteral("fixedBendDeductionMm"),
                             QStringLiteral("Fixed Bend Deduction must be finite and >= 0"));
    }
    if (!std::isfinite(rule.reliefRatio) || rule.reliefRatio < 0.05 || rule.reliefRatio > 5.0) {
        return makeRuleError(QStringLiteral("reliefRatio"),
                             QStringLiteral("Auto-Relief ratio must be finite in [0.05, 5.0]"));
    }
    if (!std::isfinite(rule.defaultCornerGapMm) || rule.defaultCornerGapMm < 0.0 ||
        rule.defaultCornerGapMm > 50.0) {
        return makeRuleError(QStringLiteral("defaultCornerGapMm"),
                             QStringLiteral("Default corner gap must be finite in [0, 50] mm"));
    }

    RuleValidationResult ok;
    ok.valid = true;
    return ok;
}

QString ShopRuleCatalog::allowanceMethodToString(BendAllowanceMethod method) {
    switch (method) {
    case BendAllowanceMethod::KFactor: return QStringLiteral("KFactor");
    case BendAllowanceMethod::BendAllowance: return QStringLiteral("BendAllowance");
    case BendAllowanceMethod::BendDeduction: return QStringLiteral("BendDeduction");
    case BendAllowanceMethod::BendTable: return QStringLiteral("BendTable");
    }
    return QStringLiteral("KFactor");
}

BendAllowanceMethod ShopRuleCatalog::allowanceMethodFromString(const QString& text, bool* ok) {
    const QString key = text.trimmed();
    if (ok) *ok = true;
    if (key.compare(QStringLiteral("KFactor"), Qt::CaseInsensitive) == 0) {
        return BendAllowanceMethod::KFactor;
    }
    if (key.compare(QStringLiteral("BendAllowance"), Qt::CaseInsensitive) == 0) {
        return BendAllowanceMethod::BendAllowance;
    }
    if (key.compare(QStringLiteral("BendDeduction"), Qt::CaseInsensitive) == 0) {
        return BendAllowanceMethod::BendDeduction;
    }
    if (key.compare(QStringLiteral("BendTable"), Qt::CaseInsensitive) == 0) {
        return BendAllowanceMethod::BendTable;
    }
    if (ok) *ok = false;
    return BendAllowanceMethod::KFactor;
}

QString ShopRuleCatalog::reliefShapeToString(AutoReliefShape shape) {
    switch (shape) {
    case AutoReliefShape::Rectangular: return QStringLiteral("Rectangular");
    case AutoReliefShape::Tear: return QStringLiteral("Tear");
    case AutoReliefShape::Obround: return QStringLiteral("Obround");
    case AutoReliefShape::Circular: return QStringLiteral("Circular");
    }
    return QStringLiteral("Obround");
}

AutoReliefShape ShopRuleCatalog::reliefShapeFromString(const QString& text, bool* ok) {
    const QString key = text.trimmed();
    if (ok) *ok = true;
    if (key.compare(QStringLiteral("Rectangular"), Qt::CaseInsensitive) == 0) {
        return AutoReliefShape::Rectangular;
    }
    if (key.compare(QStringLiteral("Tear"), Qt::CaseInsensitive) == 0) {
        return AutoReliefShape::Tear;
    }
    if (key.compare(QStringLiteral("Obround"), Qt::CaseInsensitive) == 0) {
        return AutoReliefShape::Obround;
    }
    if (key.compare(QStringLiteral("Circular"), Qt::CaseInsensitive) == 0) {
        return AutoReliefShape::Circular;
    }
    if (ok) *ok = false;
    return AutoReliefShape::Obround;
}

bool ShopRuleCatalog::addOrUpdateRule(const ShopRuleSpec& rule, RuleValidationResult* outValidation) {
    const RuleValidationResult res = validateRule(rule);
    if (outValidation) *outValidation = res;
    if (!res.valid) {
        return false; // Zero mutation on invalid rule (GB-SM-NEG-05)
    }

    for (auto& existing : m_rules) {
        if (existing.id == rule.id) {
            existing = rule;
            return true;
        }
    }
    m_rules.push_back(rule);
    if (m_activeRuleId.isEmpty()) {
        m_activeRuleId = rule.id;
    }
    return true;
}

bool ShopRuleCatalog::removeRuleById(const QString& id) {
    if (m_rules.size() <= 1U) {
        return false;
    }
    const auto it = std::find_if(m_rules.begin(), m_rules.end(),
                                 [&](const ShopRuleSpec& r) { return r.id == id; });
    if (it == m_rules.end()) {
        return false;
    }
    m_rules.erase(it);
    if (m_activeRuleId == id && !m_rules.empty()) {
        m_activeRuleId = m_rules.front().id;
    }
    return true;
}

const ShopRuleSpec* ShopRuleCatalog::findById(const QString& id) const {
    for (const auto& rule : m_rules) {
        if (rule.id == id) {
            return &rule;
        }
    }
    return nullptr;
}

bool ShopRuleCatalog::setActiveRuleId(const QString& id, QString* errorOut) {
    if (findById(id) == nullptr) {
        if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_SM_RULE: %1").arg(id);
        return false;
    }
    m_activeRuleId = id;
    return true;
}

const ShopRuleSpec& ShopRuleCatalog::activeRule() const {
    if (const ShopRuleSpec* found = findById(m_activeRuleId)) {
        return *found;
    }
    if (!m_rules.empty()) {
        return m_rules.front();
    }
    static const ShopRuleSpec kDefaultRule{};
    return kDefaultRule;
}

bool ShopRuleCatalog::importGaugeCsvText(const QString& csvText,
                                         std::vector<GaugeTableEntry>& outEntries,
                                         QString* errorOut) const {
    std::vector<GaugeTableEntry> parsed;
    const QStringList lines = csvText.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines[i].trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        const QStringList cols = line.split(QLatin1Char(','));
        if (cols.size() < 2) {
            continue;
        }
        bool tOk = false;
        const double tVal = cols[1].trimmed().toDouble(&tOk);
        if (!tOk) {
            if (i == 0) {
                continue; // Header row
            }
            if (errorOut) *errorOut = QStringLiteral("ERR_INVALID_GAUGE_CSV: invalid thickness at line %1").arg(i + 1);
            return false;
        }
        GaugeTableEntry entry;
        entry.gaugeLabel = cols[0].trimmed();
        entry.thicknessMm = tVal;
        entry.defaultRadiusMm = (cols.size() >= 3) ? cols[2].trimmed().toDouble() : tVal;
        entry.kFactor = (cols.size() >= 4) ? cols[3].trimmed().toDouble() : 0.42;
        entry.vDieWidthMm = (cols.size() >= 5) ? cols[4].trimmed().toDouble() : (8.0 * tVal);

        if (!isFinitePositive(entry.thicknessMm) || !isFinitePositive(entry.defaultRadiusMm) ||
            !std::isfinite(entry.kFactor) || entry.kFactor <= 0.0 || entry.kFactor >= 1.0 ||
            !isFinitePositive(entry.vDieWidthMm)) {
            if (errorOut) *errorOut = QStringLiteral("ERR_INVALID_GAUGE_CSV: out-of-range value at line %1").arg(i + 1);
            return false;
        }
        parsed.push_back(std::move(entry));
    }

    if (parsed.empty()) {
        if (errorOut) *errorOut = QStringLiteral("ERR_EMPTY_GAUGE_CSV");
        return false;
    }
    outEntries = std::move(parsed);
    return true;
}

} // namespace TubeCAD::SheetMetalCore
