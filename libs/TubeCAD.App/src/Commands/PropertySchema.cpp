// libs/TubeCAD.App/src/Commands/PropertySchema.cpp
#include <TubeCAD/App/Commands/PropertySchema.h>

#include <QLocale>

#include <cmath>
#include <utility>

namespace TubeCAD::App {

namespace {

constexpr int kMaxParserDepth = 128;
constexpr double kPi = 3.14159265358979323846;

enum class UnitFamily {
    Length,        // Base unit: mm (mm, cm, m, in, inch, ")
    Angle,         // Base unit: deg (deg, °, rad)
    Dimensionless  // Base unit: 1 ("", %, x)
};

struct UnitSpec {
    UnitFamily family = UnitFamily::Length;
    double defaultScale = 1.0;
    double targetScale = 1.0;
    QString dimensionlessToken;
};

struct EvalValue {
    double value = 0.0;
    bool hasExplicitUnit = false;
};

struct DepthGuard {
    int& depth;
    explicit DepthGuard(int& d) : depth(d) { ++depth; }
    ~DepthGuard() { --depth; }
};

bool isAsciiDigit(QChar ch) {
    return ch >= QLatin1Char('0') && ch <= QLatin1Char('9');
}

// Dimensional rules enforced by ExprParser:
// - Suffixes must belong to the active UnitFamily (Length, Angle, or Dimensionless).
// - '+' / '-': if one operand has an explicit unit and the other is unqualified,
//   the unqualified operand is promoted using defaultScale before combining.
// - '*': at most one operand may carry an explicit unit (rejects area e.g. "2 in * 3 in").
// - '/': divisor must be non-zero and must NOT carry an explicit unit
//   (rejects inverse/ratio ambiguities e.g. "10 / 2 mm" or "100 mm / 25 mm").
class ExprParser {
public:
    ExprParser(const QString& input, UnitSpec spec)
        : m_input(input), m_spec(std::move(spec)) {}

    std::optional<double> parse() {
        auto result = parseExpr();
        if (!result.has_value()) return std::nullopt;
        skipWhitespace();
        if (m_pos != m_input.size()) return std::nullopt;

        double finalVal = 0.0;
        if (result->hasExplicitUnit) {
            finalVal = result->value / m_spec.targetScale;
        } else if (m_spec.defaultScale == m_spec.targetScale) {
            finalVal = result->value;
        } else {
            finalVal = (result->value * m_spec.defaultScale) / m_spec.targetScale;
        }
        return std::isfinite(finalVal) ? std::optional<double>(finalVal) : std::nullopt;
    }

private:
    void skipWhitespace() {
        while (m_pos < m_input.size() && m_input[m_pos].isSpace()) ++m_pos;
    }
    bool atEnd() const { return m_pos >= m_input.size(); }
    QChar peek() const { return m_input[m_pos]; }

    std::optional<double> resolveUnitScale(const QString& unitToken) const {
        switch (m_spec.family) {
        case UnitFamily::Length:
            return NumericExprParser::unitScaleToMm(unitToken);
        case UnitFamily::Angle:
            return NumericExprParser::unitScaleToDeg(unitToken);
        case UnitFamily::Dimensionless: {
            const QString norm = unitToken.trimmed().toLower();
            if (!m_spec.dimensionlessToken.isEmpty() && norm == m_spec.dimensionlessToken) {
                return 1.0;
            }
            return std::nullopt;
        }
        }
        return std::nullopt;
    }

    std::optional<EvalValue> parseExpr() {
        DepthGuard guard(m_depth);
        if (m_depth > kMaxParserDepth) return std::nullopt;

        auto lhs = parseTerm();
        if (!lhs.has_value()) return std::nullopt;

        while (true) {
            skipWhitespace();
            if (atEnd()) break;
            const QChar op = peek();
            if (op != QLatin1Char('+') && op != QLatin1Char('-')) break;
            ++m_pos;

            auto rhs = parseTerm();
            if (!rhs.has_value()) return std::nullopt;

            double leftVal = lhs->value;
            double rightVal = rhs->value;
            const bool explicitUnit = lhs->hasExplicitUnit || rhs->hasExplicitUnit;
            if (lhs->hasExplicitUnit != rhs->hasExplicitUnit) {
                if (!lhs->hasExplicitUnit) leftVal *= m_spec.defaultScale;
                if (!rhs->hasExplicitUnit) rightVal *= m_spec.defaultScale;
            }

            const double combined = (op == QLatin1Char('+'))
                ? (leftVal + rightVal)
                : (leftVal - rightVal);
            if (!std::isfinite(combined)) return std::nullopt;
            lhs = EvalValue{combined, explicitUnit};
        }
        return lhs;
    }

    std::optional<EvalValue> parseTerm() {
        auto lhs = parseUnary();
        if (!lhs.has_value()) return std::nullopt;

        while (true) {
            skipWhitespace();
            if (atEnd()) break;
            const QChar op = peek();
            if (op != QLatin1Char('*') && op != QLatin1Char('/')) break;
            ++m_pos;

            auto rhs = parseUnary();
            if (!rhs.has_value()) return std::nullopt;

            double combined = 0.0;
            if (op == QLatin1Char('*')) {
                if (lhs->hasExplicitUnit && rhs->hasExplicitUnit) return std::nullopt;
                combined = lhs->value * rhs->value;
            } else {
                if (rhs->hasExplicitUnit || rhs->value == 0.0) return std::nullopt;
                combined = lhs->value / rhs->value;
            }
            if (!std::isfinite(combined)) return std::nullopt;
            lhs = EvalValue{combined, lhs->hasExplicitUnit || rhs->hasExplicitUnit};
        }
        return lhs;
    }

    std::optional<EvalValue> parseUnary() {
        skipWhitespace();
        if (atEnd()) return std::nullopt;

        const QChar ch = peek();
        if (ch == QLatin1Char('+') || ch == QLatin1Char('-')) {
            DepthGuard guard(m_depth);
            if (m_depth > kMaxParserDepth) return std::nullopt;
            ++m_pos;
            auto operand = parseUnary();
            if (!operand.has_value()) return std::nullopt;
            if (ch == QLatin1Char('-')) operand->value = -operand->value;
            return operand;
        }
        return parsePrimary();
    }

    std::optional<EvalValue> parsePrimary() {
        skipWhitespace();
        if (atEnd()) return std::nullopt;

        if (peek() == QLatin1Char('(')) {
            ++m_pos;
            auto inner = parseExpr();
            if (!inner.has_value()) return std::nullopt;
            skipWhitespace();
            if (atEnd() || peek() != QLatin1Char(')')) return std::nullopt;
            ++m_pos;
            return applyOptionalUnit(*inner);
        }

        auto number = parseNumber();
        if (!number.has_value()) return std::nullopt;
        return applyOptionalUnit(EvalValue{*number, false});
    }

    std::optional<double> parseNumber() {
        skipWhitespace();
        const qsizetype start = m_pos;
        int digitCount = 0;

        while (!atEnd() && isAsciiDigit(peek())) {
            ++m_pos;
            ++digitCount;
        }
        if (!atEnd() && peek() == QLatin1Char('.')) {
            ++m_pos;
            while (!atEnd() && isAsciiDigit(peek())) {
                ++m_pos;
                ++digitCount;
            }
        }
        if (digitCount == 0) return std::nullopt;

        if (!atEnd() && (peek() == QLatin1Char('e') || peek() == QLatin1Char('E'))) {
            ++m_pos;
            if (!atEnd() && (peek() == QLatin1Char('+') || peek() == QLatin1Char('-'))) {
                ++m_pos;
            }
            int expDigits = 0;
            while (!atEnd() && isAsciiDigit(peek())) {
                ++m_pos;
                ++expDigits;
            }
            if (expDigits == 0) return std::nullopt;
        }

        const QString token = m_input.mid(start, m_pos - start);
        bool ok = false;
        const double value = QLocale::c().toDouble(token, &ok);
        return (ok && std::isfinite(value)) ? std::optional<double>(value) : std::nullopt;
    }

    std::optional<EvalValue> applyOptionalUnit(EvalValue base) {
        skipWhitespace();
        if (atEnd()) return base;

        QString unitToken;
        const QChar ch = peek();
        if (ch == QLatin1Char('"') || ch == QChar(0x00B0) || ch == QLatin1Char('%')) {
            unitToken = QString(ch);
            ++m_pos;
        } else if (ch.isLetter()) {
            const qsizetype start = m_pos;
            while (!atEnd() && peek().isLetter()) ++m_pos;
            unitToken = m_input.mid(start, m_pos - start);
        } else {
            return base;
        }

        if (base.hasExplicitUnit) return std::nullopt;
        const auto scale = resolveUnitScale(unitToken);
        if (!scale.has_value()) return std::nullopt;

        const double scaled = base.value * (*scale);
        if (!std::isfinite(scaled)) return std::nullopt;
        return EvalValue{scaled, true};
    }

    const QString& m_input;
    UnitSpec m_spec;
    qsizetype m_pos = 0;
    int m_depth = 0;
};

} // namespace

QString propertyFieldKey(const PropertyField& field) {
    return std::visit([](const auto& item) { return item.key; }, field);
}

void PropertySchema::addField(PropertyField field) {
    fields.push_back(std::move(field));
}

int PropertySchema::fieldCount() const {
    return static_cast<int>(fields.size());
}

int PropertySchema::pickSlotCount() const {
    int count = 0;
    for (const auto& field : fields) {
        if (std::holds_alternative<PickSlotField>(field)) ++count;
    }
    return count;
}

const PickSlotField* PropertySchema::findPickSlot(int index) const {
    if (index < 0) return nullptr;
    int current = 0;
    for (const auto& field : fields) {
        if (const auto* slot = std::get_if<PickSlotField>(&field)) {
            if (current == index) return slot;
            ++current;
        }
    }
    return nullptr;
}

const PickSlotField* PropertySchema::findPickSlotByKey(const QString& key) const {
    for (const auto& field : fields) {
        if (const auto* slot = std::get_if<PickSlotField>(&field)) {
            if (slot->key == key) return slot;
        }
    }
    return nullptr;
}

int PropertySchema::pickSlotIndexForKey(const QString& key) const {
    int current = 0;
    for (const auto& field : fields) {
        if (const auto* slot = std::get_if<PickSlotField>(&field)) {
            if (slot->key == key) return current;
            ++current;
        }
    }
    return -1;
}

const PropertyField* PropertySchema::findFieldByKey(const QString& key) const {
    for (const auto& field : fields) {
        if (propertyFieldKey(field) == key) return &field;
    }
    return nullptr;
}

std::optional<double> NumericExprParser::unitScaleToMm(const QString& unit) {
    const QString u = unit.trimmed().toLower();
    if (u == QLatin1String("mm")) return 1.0;
    if (u == QLatin1String("cm")) return 10.0;
    if (u == QLatin1String("m")) return 1000.0;
    if (u == QLatin1String("in") || u == QLatin1String("inch") || u == QLatin1String("\"")) {
        return 25.4;
    }
    return std::nullopt;
}

std::optional<double> NumericExprParser::unitScaleToDeg(const QString& unit) {
    const QString u = unit.trimmed().toLower();
    if (u == QLatin1String("deg") || u == QString(QChar(0x00B0))) return 1.0;
    if (u == QLatin1String("rad")) return 180.0 / kPi;
    return std::nullopt;
}

std::optional<double> NumericExprParser::evaluateMm(
    const QString& expr,
    const QString& defaultUnit)
{
    if (expr.trimmed().isEmpty()) return std::nullopt;

    double defaultScale = 1.0;
    if (!defaultUnit.trimmed().isEmpty()) {
        const auto resolved = unitScaleToMm(defaultUnit);
        if (!resolved.has_value()) return std::nullopt;
        defaultScale = *resolved;
    }

    ExprParser parser(expr, UnitSpec{UnitFamily::Length, defaultScale, 1.0, {}});
    return parser.parse();
}

std::optional<double> NumericExprParser::evaluateDeg(
    const QString& expr,
    const QString& defaultUnit)
{
    if (expr.trimmed().isEmpty()) return std::nullopt;

    double defaultScale = 1.0;
    if (!defaultUnit.trimmed().isEmpty()) {
        const auto resolved = unitScaleToDeg(defaultUnit);
        if (!resolved.has_value()) return std::nullopt;
        defaultScale = *resolved;
    }

    ExprParser parser(expr, UnitSpec{UnitFamily::Angle, defaultScale, 1.0, {}});
    return parser.parse();
}

std::optional<double> NumericExprParser::evaluateInUnit(
    const QString& expr,
    const QString& targetUnit)
{
    if (expr.trimmed().isEmpty()) return std::nullopt;

    const QString norm = targetUnit.trimmed().toLower();
    if (const auto mmScale = unitScaleToMm(norm); mmScale.has_value()) {
        ExprParser parser(expr, UnitSpec{UnitFamily::Length, *mmScale, *mmScale, {}});
        return parser.parse();
    }
    if (const auto degScale = unitScaleToDeg(norm); degScale.has_value()) {
        ExprParser parser(expr, UnitSpec{UnitFamily::Angle, *degScale, *degScale, {}});
        return parser.parse();
    }
    if (norm.isEmpty() || norm == QLatin1String("%") || norm == QLatin1String("x")) {
        ExprParser parser(expr, UnitSpec{UnitFamily::Dimensionless, 1.0, 1.0, norm});
        return parser.parse();
    }
    return std::nullopt;
}

} // namespace TubeCAD::App
