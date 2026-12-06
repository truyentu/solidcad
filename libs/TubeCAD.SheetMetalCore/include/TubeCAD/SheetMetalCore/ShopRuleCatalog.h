// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/ShopRuleCatalog.h
// Layer 2 Unified Shop Sheet-Metal Rules (UP-02) & Gauge CSV loader (ZERO VTK/QtGui/QtWidgets).
#pragma once

#include <QString>

#include <algorithm>
#include <vector>

namespace TubeCAD::SheetMetalCore {

enum class BendAllowanceMethod {
    KFactor = 0,
    BendAllowance = 1,
    BendDeduction = 2,
    BendTable = 3
};

enum class AutoReliefShape {
    Rectangular = 0,
    Tear = 1,
    Obround = 2,
    Circular = 3
};

struct ShopRuleSpec {
    QString id = QStringLiteral("SS400-2.0-V16");
    QString name = QStringLiteral("SS400 2.0mm V16");
    QString material = QStringLiteral("SS400 Steel");
    double thicknessMm = 2.0;
    double insideRadiusMm = 2.0;
    double vDieWidthMm = 16.0;
    BendAllowanceMethod allowanceMethod = BendAllowanceMethod::KFactor;
    double kFactor = 0.42;
    double fixedBendAllowanceMm = 0.0;
    double fixedBendDeductionMm = 0.0;
    AutoReliefShape reliefShape = AutoReliefShape::Obround;
    double reliefRatio = 0.5;
    double defaultCornerGapMm = 0.50;
    bool syncAllBendsKeepOverrides = true;

    double minFlangeLengthMm() const noexcept {
        return std::max(4.0 * thicknessMm + insideRadiusMm, 0.7 * vDieWidthMm);
    }
    double minHoleToBendMm() const noexcept {
        return 2.5 * thicknessMm + insideRadiusMm;
    }
    double minSlotToBendMm() const noexcept {
        return 4.0 * thicknessMm + insideRadiusMm;
    }
    double minReliefDepthMm() const noexcept {
        return thicknessMm + insideRadiusMm;
    }
};

struct RuleValidationResult {
    bool valid = false;
    QString errorCode;
    QString fieldName;
    QString message;
};

struct GaugeTableEntry {
    QString gaugeLabel;
    double thicknessMm = 0.0;
    double defaultRadiusMm = 0.0;
    double kFactor = 0.42;
    double vDieWidthMm = 0.0;
};

class ShopRuleCatalog {
public:
    ShopRuleCatalog();

    static ShopRuleCatalog createDefaultVnShopCatalog();
    static RuleValidationResult validateRule(const ShopRuleSpec& rule);

    static QString allowanceMethodToString(BendAllowanceMethod method);
    static BendAllowanceMethod allowanceMethodFromString(const QString& text, bool* ok = nullptr);
    static QString reliefShapeToString(AutoReliefShape shape);
    static AutoReliefShape reliefShapeFromString(const QString& text, bool* ok = nullptr);

    bool addOrUpdateRule(const ShopRuleSpec& rule, RuleValidationResult* outValidation = nullptr);
    bool removeRuleById(const QString& id);

    const ShopRuleSpec* findById(const QString& id) const;
    const std::vector<ShopRuleSpec>& rules() const noexcept { return m_rules; }

    bool setActiveRuleId(const QString& id, QString* errorOut = nullptr);
    QString activeRuleId() const noexcept { return m_activeRuleId; }
    const ShopRuleSpec& activeRule() const;

    bool importGaugeCsvText(const QString& csvText,
                            std::vector<GaugeTableEntry>& outEntries,
                            QString* errorOut = nullptr) const;

private:
    std::vector<ShopRuleSpec> m_rules;
    QString m_activeRuleId;
};

} // namespace TubeCAD::SheetMetalCore
