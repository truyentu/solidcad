// libs/TubeCAD.App/include/TubeCAD/App/Commands/PropertySchema.h
#pragma once

#include <TubeCAD/App/Commands/CommandDescriptor.h>

#include <QString>
#include <QStringList>

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

namespace TubeCAD::App {

struct PickSlotField {
    QString key;
    QString label;
    uint32_t selectionMask = 0;
    int minCount = 1;
    int maxCount = 1;
    bool autoAdvance = true;
    QString tabGroup = {};
};

struct NumericExprField {
    QString key;
    QString label;
    QString unit = QStringLiteral("mm");
    double minVal = -1e9;
    double maxVal = 1e9;
    double step = 1.0;
    double defaultVal = 0.0;
    QString tabGroup = {};
};

struct SegmentedToggleField {
    QString key;
    QString label;
    QStringList options;
    int defaultIndex = 0;
    QString tabGroup = {};
};

struct CheckboxField {
    QString key;
    QString label;
    bool defaultVal = false;
    QString tabGroup = {};
};

struct SliderField {
    QString key;
    QString label;
    double minVal = 0.0;
    double maxVal = 100.0;
    double defaultVal = 0.0;
    QString tabGroup = {};
};

struct LiveMetricBanner {
    QString key;
    QString label;
    DiagnosticSeverity severity = DiagnosticSeverity::Info;
    QString text;
};

using PropertyField = std::variant<
    PickSlotField,
    NumericExprField,
    SegmentedToggleField,
    CheckboxField,
    SliderField,
    LiveMetricBanner
>;

QString propertyFieldKey(const PropertyField& field);

struct PropertySchema {
    std::vector<PropertyField> fields;

    void addField(PropertyField field);
    int fieldCount() const;
    int pickSlotCount() const;
    const PickSlotField* findPickSlot(int index) const;
    const PickSlotField* findPickSlotByKey(const QString& key) const;
    int pickSlotIndexForKey(const QString& key) const;
    const PropertyField* findFieldByKey(const QString& key) const;
    bool isEmpty() const { return fields.empty(); }
};

class NumericExprParser {
public:
    static std::optional<double> evaluateMm(
        const QString& expr,
        const QString& defaultUnit = QStringLiteral("mm"));

    static std::optional<double> evaluateDeg(
        const QString& expr,
        const QString& defaultUnit = QStringLiteral("deg"));

    static std::optional<double> evaluateInUnit(
        const QString& expr,
        const QString& targetUnit);

    static std::optional<double> unitScaleToMm(const QString& unit);
    static std::optional<double> unitScaleToDeg(const QString& unit);
};

} // namespace TubeCAD::App
