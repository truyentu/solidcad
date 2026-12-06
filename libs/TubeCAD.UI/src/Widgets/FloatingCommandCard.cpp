// libs/TubeCAD.UI/src/Widgets/FloatingCommandCard.cpp
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include "FloatingCommandCardHelpers.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLayoutItem>
#include <QLineEdit>
#include <QMetaType>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSlider>
#include <QStringList>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <type_traits>
#include <utility>
#include <variant>

namespace TubeCAD::UI {

using namespace Detail;

FloatingCommandCard::FloatingCommandCard(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("FloatingCommandCard"));
    setFrameShape(QFrame::StyledPanel);
    setMinimumWidth(268);
    setMaximumWidth(308);
    setupChrome();
}

void FloatingCommandCard::setupChrome() {
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(12, 10, 12, 10);
    rootLayout->setSpacing(8);

    m_headerHost = new QWidget(this);
    m_headerHost->setProperty("cardContainer", true);
    auto* headerLayout = new QHBoxLayout(m_headerHost);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(4);
    m_titleLabel = new QLabel(QStringLiteral("Command"), m_headerHost);
    m_titleLabel->setObjectName(QStringLiteral("FloatingCommandCardTitle"));
    m_closeButton = new QPushButton(QStringLiteral("\u00D7"), m_headerHost);
    m_closeButton->setObjectName(QStringLiteral("FloatingCommandCardClose"));
    m_closeButton->setFixedSize(24, 24);
    m_closeButton->setToolTip(QStringLiteral("Cancel (Esc)"));
    connect(m_closeButton, &QPushButton::clicked, this, &FloatingCommandCard::cancelRequested);
    headerLayout->addWidget(m_titleLabel, 1);
    headerLayout->addWidget(m_closeButton);
    rootLayout->addWidget(m_headerHost);
    setupCompactChrome(m_headerHost);

    m_fieldsScrollArea = new ContentSizedScrollArea(this);
    m_fieldsScrollArea->setObjectName(QStringLiteral("FloatingCommandCardScrollArea"));
    m_fieldsScrollArea->setFrameShape(QFrame::NoFrame);
    m_fieldsScrollArea->setWidgetResizable(true);
    m_fieldsScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_fieldsScrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    if (QWidget* vp = m_fieldsScrollArea->viewport()) {
        vp->setAutoFillBackground(false);
        vp->setProperty("cardContainer", true);
    }

    m_fieldsContainer = new QWidget(m_fieldsScrollArea);
    m_fieldsContainer->setObjectName(QStringLiteral("FloatingCommandCardFieldsHost"));
    m_fieldsContainer->setProperty("cardContainer", true);
    m_fieldsLayout = new QVBoxLayout(m_fieldsContainer);
    m_fieldsLayout->setContentsMargins(0, 0, 2, 0);
    m_fieldsLayout->setSpacing(6);
    m_fieldsScrollArea->setWidget(m_fieldsContainer);
    rootLayout->addWidget(m_fieldsScrollArea, 1);

    m_liveMetricsContainer = new QWidget(this);
    m_liveMetricsContainer->setProperty("cardContainer", true);
    m_liveMetricsLayout = new QVBoxLayout(m_liveMetricsContainer);
    m_liveMetricsLayout->setContentsMargins(0, 0, 0, 0);
    m_liveMetricsLayout->setSpacing(4);
    m_liveMetricsContainer->setVisible(false);
    rootLayout->addWidget(m_liveMetricsContainer);

    m_validationBanner = new QLabel(this);
    m_validationBanner->setObjectName(QStringLiteral("FloatingCommandCardValidation"));
    m_validationBanner->setWordWrap(true);
    m_validationBanner->setVisible(false);
    rootLayout->addWidget(m_validationBanner);

    m_footerHost = new QWidget(this);
    m_footerHost->setProperty("cardContainer", true);
    auto* footerLayout = new QHBoxLayout(m_footerHost);
    footerLayout->setContentsMargins(0, 4, 0, 0);
    footerLayout->addStretch(1);

    m_cancelButton = new QPushButton(QStringLiteral("Cancel (Esc)"), m_footerHost);
    m_cancelButton->setObjectName(QStringLiteral("FloatingCommandCardCancel"));
    m_okButton = new QPushButton(QStringLiteral("OK (Enter)"), m_footerHost);
    m_okButton->setObjectName(QStringLiteral("FloatingCommandCardOk"));

    connect(m_cancelButton, &QPushButton::clicked, this, &FloatingCommandCard::cancelRequested);
    connect(m_okButton, &QPushButton::clicked, this, &FloatingCommandCard::commitRequested);
    footerLayout->addWidget(m_cancelButton);
    footerLayout->addWidget(m_okButton);
    rootLayout->addWidget(m_footerHost);
}

void FloatingCommandCard::bindSchema(
    const TubeCAD::App::CommandDescriptor& descriptor,
    const TubeCAD::App::PropertySchema& schema)
{
    clearCard();
    m_commandId = descriptor.id;
    m_titleLabel->setText(descriptor.label.isEmpty() ? descriptor.id : descriptor.label);

    for (const auto& field : schema.fields) {
        std::visit([this](const auto& item) {
            using FieldT = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<FieldT, TubeCAD::App::PickSlotField>) addPickSlotField(item);
            else if constexpr (std::is_same_v<FieldT, TubeCAD::App::NumericExprField>) addNumericExprField(item);
            else if constexpr (std::is_same_v<FieldT, TubeCAD::App::SegmentedToggleField>) addSegmentedToggleField(item);
            else if constexpr (std::is_same_v<FieldT, TubeCAD::App::CheckboxField>) addCheckboxField(item);
            else if constexpr (std::is_same_v<FieldT, TubeCAD::App::SliderField>) addSliderField(item);
            else if constexpr (std::is_same_v<FieldT, TubeCAD::App::LiveMetricBanner>) addLiveMetricBanner(item);
        }, field);
    }

    if (!m_pickSlotButtons.empty()) setActivePickSlot(0);
    setValidationSummary(TubeCAD::App::ValidationSummary::ok());

    showLayoutChildrenSafely(m_fieldsLayout);
    showLayoutChildrenSafely(m_liveMetricsLayout);
    m_fieldsContainer->show();
    if (m_collapsed) setCollapsed(false);
    updateContextualSelectionIntent();
    rebuildTabBarForSchema(schema);
    applyProgressiveDisclosure();
    syncCompactMetricsVisibility();
    m_fieldsLayout->activate();
    m_liveMetricsLayout->activate();
    if (m_fieldsScrollArea) m_fieldsScrollArea->updateGeometry();
    if (QLayout* rootLayout = layout()) rootLayout->activate();
    adjustSize();
}

void FloatingCommandCard::clearLayoutWidgets(QVBoxLayout* targetLayout) {
    if (!targetLayout) return;
    while (QLayoutItem* item = targetLayout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->disconnect(this);
            for (QObject* child : widget->findChildren<QObject*>()) {
                child->disconnect(this);
                if (auto* group = qobject_cast<QButtonGroup*>(child)) group->deleteLater();
            }
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
}

void FloatingCommandCard::clearCard() {
    clearLayoutWidgets(m_fieldsLayout);
    clearLayoutWidgets(m_liveMetricsLayout);
    m_commandId.clear();
    m_titleLabel->setText(QStringLiteral("Command"));
    m_pickSlotButtons.clear(); m_pickSlotCounts.clear(); m_pickSlotMasks.clear();
    m_pickSlotKeys.clear(); m_pickSlotLabels.clear(); m_chipRowHosts.clear();
    m_fieldWidgets.clear(); m_fieldRows.clear();
    m_liveMetricLabels.clear(); m_liveMetricPrefixes.clear(); m_invalidNumericKeys.clear();
    m_tabNames.clear(); m_fieldTabGroups.clear(); m_activeTabIndex = 0;
    if (m_tabBarHost) m_tabBarHost->hide();
    m_fieldWidgetCount = 0; m_activePickSlot = -1;
    m_validationValid = true; m_userDragged = false;
    m_liveMetricsContainer->setVisible(false);
    m_validationBanner->clear(); m_validationBanner->setVisible(false);
    updateContextualSelectionIntent();
    updateCommitEnabled();
}

QWidget* FloatingCommandCard::fieldWidget(const QString& key) const { return m_fieldWidgets.value(key, nullptr); }
QWidget* FloatingCommandCard::fieldRow(const QString& key) const { return m_fieldRows.value(key, m_fieldWidgets.value(key, nullptr)); }
bool FloatingCommandCard::isCommitEnabled() const { return m_okButton != nullptr && m_okButton->isEnabled(); }

void FloatingCommandCard::setActivePickSlot(int index) {
    if (index < -1 || index >= static_cast<int>(m_pickSlotButtons.size())) return;
    m_activePickSlot = index;
    updatePickSlotStyles();
    updateContextualSelectionIntent();
}

void FloatingCommandCard::setPickSlotCount(int index, int count) {
    if (index < 0 || index >= static_cast<int>(m_pickSlotButtons.size())) return;
    const auto idx = static_cast<std::size_t>(index);
    m_pickSlotCounts[idx] = std::max(0, count);
    m_pickSlotButtons[idx]->setText(formatSelectionCount(m_pickSlotCounts[idx]));
}

void FloatingCommandCard::syncPropertyValue(const QString& key, const QVariant& value) {
    QWidget* w = m_fieldWidgets.value(key, nullptr);
    if (!w) return;
    if (auto* edit = qobject_cast<QLineEdit*>(w)) {
        const int tid = value.typeId();
        const QString text = (tid == QMetaType::Double || tid == QMetaType::Float || tid == QMetaType::Int)
            ? formatNumber(value.toDouble()) : value.toString();
        const QSignalBlocker blocker(edit);
        edit->setText(text);
        edit->setProperty("invalidExpr", false);
        repolishWidget(edit);
        m_invalidNumericKeys.remove(key);
        updateCommitEnabled();
    } else if (auto* check = qobject_cast<QCheckBox*>(w)) {
        const QSignalBlocker blocker(check);
        check->setChecked(value.toBool());
    } else if (auto* combo = qobject_cast<QComboBox*>(w)) {
        const QSignalBlocker blocker(combo);
        if (value.typeId() == QMetaType::QString) {
            const int idx = combo->findText(value.toString(), Qt::MatchFixedString);
            if (idx >= 0) combo->setCurrentIndex(idx);
        } else {
            const int idx = value.toInt();
            if (idx >= 0 && idx < combo->count()) combo->setCurrentIndex(idx);
        }
    } else if (auto* slider = qobject_cast<QSlider*>(w)) {
        const double minVal = slider->property("sliderMin").toDouble();
        const double maxVal = slider->property("sliderMax").toDouble();
        const double span = maxVal - minVal;
        if (std::isfinite(span) && span > 0.0 && value.canConvert<double>()) {
            const double val = std::clamp(value.toDouble(), minVal, maxVal);
            const int pos = std::clamp(static_cast<int>(std::llround(((val - minVal) / span) * kSliderResolution)), 0, kSliderResolution);
            const QSignalBlocker blocker(slider);
            slider->setValue(pos);
            if (auto* readout = qobject_cast<QLabel*>(slider->property("sliderReadout").value<QObject*>())) {
                readout->setText(QString::number(val, 'f', 2));
            }
        }
    } else if (auto* group = w->findChild<QButtonGroup*>()) {
        if (auto* btn = group->button(value.toInt())) {
            const QSignalBlocker gBlock(group);
            const QSignalBlocker bBlock(btn);
            btn->setChecked(true);
        }
    }
    applyProgressiveDisclosure();
}

void FloatingCommandCard::setSliderRange(const QString& key, double minVal, double maxVal, double currentVal) {
    auto* slider = qobject_cast<QSlider*>(m_fieldWidgets.value(key, nullptr));
    if (!slider) return;
    const bool boundsFinite = std::isfinite(minVal) && std::isfinite(maxVal);
    const double lo = std::isfinite(minVal) ? minVal : 0.0;
    const double hi = boundsFinite ? maxVal : lo;
    const double span = boundsFinite ? (hi - lo) : 0.0;
    const bool validRange = boundsFinite && (hi > lo) && std::isfinite(span);
    const double safeCur = std::isfinite(currentVal) ? currentVal : lo;
    const double clampedVal = validRange ? std::clamp(safeCur, lo, hi) : lo;

    const QSignalBlocker blocker(slider);
    slider->setProperty("sliderMin", lo);
    slider->setProperty("sliderMax", hi);
    if (validRange) {
        slider->setEnabled(true);
        slider->setRange(0, kSliderResolution);
        const int pos = std::clamp(static_cast<int>(std::llround(((clampedVal - lo) / span) * kSliderResolution)), 0, kSliderResolution);
        slider->setValue(pos);
    } else {
        slider->setRange(0, 0);
        slider->setValue(0);
        slider->setEnabled(false);
    }
    if (auto* readout = qobject_cast<QLabel*>(slider->property("sliderReadout").value<QObject*>())) {
        readout->setText(QString::number(clampedVal, 'f', 2));
    }
}

void FloatingCommandCard::setValidationSummary(const TubeCAD::App::ValidationSummary& summary) {
    m_validationValid = summary.valid && !summary.hasErrors();
    updateCommitEnabled();

    if (summary.diagnostics.empty()) {
        m_validationBanner->setVisible(!m_validationValid);
        m_validationBanner->setText(m_validationValid ? QString() : QStringLiteral("Validation failed."));
        if (!m_validationValid) {
            m_validationBanner->setProperty("bannerSeverity", severityPropertyValue(TubeCAD::App::DiagnosticSeverity::Error));
            repolishWidget(m_validationBanner);
        }
        return;
    }

    auto highest = TubeCAD::App::DiagnosticSeverity::Info;
    QStringList lines;
    for (const auto& diag : summary.diagnostics) {
        if (diag.severity == TubeCAD::App::DiagnosticSeverity::Error) highest = TubeCAD::App::DiagnosticSeverity::Error;
        else if (diag.severity == TubeCAD::App::DiagnosticSeverity::Warning && highest != TubeCAD::App::DiagnosticSeverity::Error) {
            highest = TubeCAD::App::DiagnosticSeverity::Warning;
        }
        lines.append(formatValidationLine(diag.code, diag.message));
    }

    m_validationBanner->setText(lines.join(QLatin1Char('\n')));
    m_validationBanner->setProperty("bannerSeverity", severityPropertyValue(highest));
    repolishWidget(m_validationBanner);
    m_validationBanner->setVisible(!m_collapsed);
    syncCompactMetricsVisibility();
}

void FloatingCommandCard::setLiveMetric(
    const QString& key, const QString& text, TubeCAD::App::DiagnosticSeverity severity)
{
    if (QLabel* label = m_liveMetricLabels.value(key, nullptr)) {
        const QString prefix = m_liveMetricPrefixes.value(key);
        label->setText(prefix.isEmpty() ? text : QStringLiteral("%1: %2").arg(prefix, text));
        label->setProperty("bannerSeverity", severityPropertyValue(severity));
        repolishWidget(label);
    }
}

void FloatingCommandCard::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) { emit cancelRequested(); event->accept(); return; }
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && isCommitEnabled()) {
        emit commitRequested(); event->accept(); return;
    }
    QFrame::keyPressEvent(event);
}

void FloatingCommandCard::addPickSlotField(const TubeCAD::App::PickSlotField& field) {
    auto* wrap = new QWidget(m_fieldsContainer);
    wrap->setProperty("cardContainer", true);
    auto* wrapLay = new QVBoxLayout(wrap);
    wrapLay->setContentsMargins(0, 0, 0, 0); wrapLay->setSpacing(3);
    auto [row, layout] = makeFieldRow(wrap);
    auto* button = new QPushButton(formatSelectionCount(0), row);
    button->setObjectName(QStringLiteral("pickSlot_%1").arg(field.key));
    button->setProperty("pickSlotButton", true);
    button->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    const int slotIndex = static_cast<int>(m_pickSlotButtons.size());
    m_pickSlotButtons.push_back(button); m_pickSlotCounts.push_back(0);
    m_pickSlotMasks.push_back(field.selectionMask);
    m_pickSlotKeys.push_back(field.key); m_pickSlotLabels.push_back(field.label);
    m_fieldWidgets.insert(field.key, button); m_fieldRows.insert(field.key, wrap);
    connect(button, &QPushButton::clicked, this, [this, slotIndex]() {
        setActivePickSlot(slotIndex); emit pickSlotSelected(slotIndex);
    });
    auto* lbl = new QLabel(field.label, row);
    lbl->setWordWrap(true); lbl->setMinimumWidth(0);
    layout->addWidget(lbl, 1); layout->addWidget(button, 0);
    wrapLay->addWidget(row);
    attachPickSlotChipHost(wrap, wrapLay);
    m_fieldsLayout->addWidget(wrap); wrap->show();
    ++m_fieldWidgetCount;
    updatePickSlotStyles();
}

void FloatingCommandCard::addNumericExprField(const TubeCAD::App::NumericExprField& field) {
    auto [row, layout] = makeFieldRow(m_fieldsContainer);
    const QString labelText = field.unit.isEmpty() ? field.label : QStringLiteral("%1 (%2)").arg(field.label, field.unit);
    const double safeDefault = std::isfinite(field.defaultVal) ? field.defaultVal : 0.0;
    auto* edit = new QLineEdit(formatNumber(safeDefault), row);
    edit->setObjectName(QStringLiteral("numericExpr_%1").arg(field.key));
    edit->setMinimumWidth(84);
    edit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    edit->setProperty("invalidExpr", false);
    m_fieldWidgets.insert(field.key, edit);

    const QString key = field.key, unit = field.unit;
    const double minVal = field.minVal, maxVal = field.maxVal;
    connect(edit, &QLineEdit::editingFinished, this, [this, edit, key, unit, minVal, maxVal]() {
        const auto evaluated = TubeCAD::App::NumericExprParser::evaluateInUnit(edit->text(), unit);
        const bool valid = evaluated.has_value() && *evaluated >= minVal && *evaluated <= maxVal;
        edit->setProperty("invalidExpr", !valid);
        repolishWidget(edit);
        if (!valid) { m_invalidNumericKeys.insert(key); updateCommitEnabled(); return; }
        m_invalidNumericKeys.remove(key);
        updateCommitEnabled();
        emit propertyChanged(key, QVariant::fromValue(*evaluated));
    });

    layout->addWidget(new QLabel(labelText, row));
    layout->addWidget(edit, 1);
    m_fieldRows.insert(field.key, row);
    m_fieldsLayout->addWidget(row);
    row->show();
    ++m_fieldWidgetCount;
}

void FloatingCommandCard::addSegmentedToggleField(const TubeCAD::App::SegmentedToggleField& field) {
    const int optionCount = static_cast<int>(field.options.size());
    const int defaultIdx = optionCount > 0 ? std::clamp(field.defaultIndex, 0, optionCount - 1) : -1;
    int totalChars = 0;
    for (const QString& opt : field.options) totalChars += opt.size();
    const QString key = field.key;

    if (optionCount > kComboOptionLimit || totalChars > kComboTotalCharsLimit) {
        auto [row, layout] = makeFieldRow(m_fieldsContainer);
        if (!field.label.isEmpty()) layout->addWidget(new QLabel(field.label, row));
        auto* combo = new QComboBox(row);
        combo->setObjectName(QStringLiteral("combo_%1").arg(field.key));
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        combo->setMinimumContentsLength(6); combo->setMinimumWidth(0);
        combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        combo->addItems(field.options);
        if (defaultIdx >= 0) combo->setCurrentIndex(defaultIdx);
        connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, key](int idx) {
            applyProgressiveDisclosure();
            emit propertyChanged(key, QVariant::fromValue(idx));
        });
        layout->addWidget(combo, 1);
        m_fieldWidgets.insert(field.key, combo);
        m_fieldRows.insert(field.key, row);
        m_fieldsLayout->addWidget(row);
        row->show();
        ++m_fieldWidgetCount;
        return;
    }

    auto* row = new QWidget(m_fieldsContainer);
    row->setProperty("cardContainer", true);
    auto* layout = new QVBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    if (!field.label.isEmpty()) layout->addWidget(new QLabel(field.label, row));

    auto [buttonsContainer, buttonsLayout] = makeFieldRow(row);
    buttonsLayout->setSpacing(4);
    auto* group = new QButtonGroup(buttonsContainer);
    group->setExclusive(true);

    for (int i = 0; i < optionCount; ++i) {
        auto* btn = new QPushButton(field.options[i], buttonsContainer);
        btn->setMinimumWidth(0);
        btn->setCheckable(true);
        btn->setChecked(i == defaultIdx);
        btn->setProperty("segmentedToggle", true);
        group->addButton(btn, i);
        buttonsLayout->addWidget(btn, 1);
    }
    connect(group, &QButtonGroup::idToggled, this, [this, key](int id, bool checked) {
        if (!checked) return;
        applyProgressiveDisclosure();
        emit propertyChanged(key, QVariant::fromValue(id));
    });

    layout->addWidget(buttonsContainer);
    m_fieldWidgets.insert(field.key, buttonsContainer);
    m_fieldRows.insert(field.key, row);
    m_fieldsLayout->addWidget(row);
    row->show();
    ++m_fieldWidgetCount;
}

void FloatingCommandCard::addCheckboxField(const TubeCAD::App::CheckboxField& field) {
    QString escapedLabel = field.label;
    escapedLabel.replace(QLatin1Char('&'), QStringLiteral("&&"));
    auto* check = new QCheckBox(escapedLabel, m_fieldsContainer);
    check->setObjectName(QStringLiteral("checkbox_%1").arg(field.key));
    check->setChecked(field.defaultVal);

    const QString key = field.key;
    connect(check, &QCheckBox::toggled, this, [this, key](bool checked) {
        applyProgressiveDisclosure();
        emit propertyChanged(key, QVariant::fromValue(checked));
    });

    m_fieldWidgets.insert(field.key, check);
    m_fieldRows.insert(field.key, check);
    m_fieldsLayout->addWidget(check);
    check->show();
    ++m_fieldWidgetCount;
}

void FloatingCommandCard::addSliderField(const TubeCAD::App::SliderField& field) {
    auto [row, layout] = makeFieldRow(m_fieldsContainer);
    auto* slider = new QSlider(Qt::Horizontal, row);
    slider->setMinimumWidth(48);
    auto* readout = new QLabel(row);
    readout->setMinimumWidth(34);
    readout->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    slider->setProperty("sliderReadout", QVariant::fromValue<QObject*>(readout));

    const QString key = field.key;
    connect(slider, &QSlider::valueChanged, this, [this, slider, readout, key](int pos) {
        const double sMin = slider->property("sliderMin").toDouble();
        const double sMax = slider->property("sliderMax").toDouble();
        const double sSpan = sMax - sMin;
        const bool ok = std::isfinite(sMin) && std::isfinite(sMax) && std::isfinite(sSpan) && (sMax > sMin);
        const int clampedPos = std::clamp(pos, 0, kSliderResolution);
        const double raw = ok ? (sMin + (static_cast<double>(clampedPos) / kSliderResolution) * sSpan) : sMin;
        const double value = ok ? std::clamp(raw, sMin, sMax) : sMin;
        readout->setText(QString::number(value, 'f', 2));
        emit propertyChanged(key, QVariant::fromValue(value));
    });

    layout->addWidget(new QLabel(field.label, row));
    layout->addWidget(slider, 1);
    layout->addWidget(readout);
    m_fieldWidgets.insert(field.key, slider);
    m_fieldRows.insert(field.key, row);
    setSliderRange(field.key, field.minVal, field.maxVal, field.defaultVal);
    m_fieldsLayout->addWidget(row);
    row->show();
    ++m_fieldWidgetCount;
}

void FloatingCommandCard::addLiveMetricBanner(const TubeCAD::App::LiveMetricBanner& field) {
    const QString text = field.label.isEmpty() ? field.text : QStringLiteral("%1: %2").arg(field.label, field.text);
    auto* banner = new QLabel(text, m_liveMetricsContainer);
    banner->setObjectName(QStringLiteral("liveMetric_%1").arg(field.key));
    banner->setWordWrap(true);
    banner->setProperty("bannerSeverity", severityPropertyValue(field.severity));

    m_liveMetricLabels.insert(field.key, banner);
    m_liveMetricPrefixes.insert(field.key, field.label);
    m_fieldWidgets.insert(field.key, banner);
    m_liveMetricsLayout->addWidget(banner);
    m_liveMetricsContainer->setVisible(true);
    banner->show();
    ++m_fieldWidgetCount;
}

void FloatingCommandCard::updatePickSlotStyles() {
    for (std::size_t i = 0; i < m_pickSlotButtons.size(); ++i) {
        const bool isActive = (static_cast<int>(i) == m_activePickSlot);
        m_pickSlotButtons[i]->setProperty("activeSlot", isActive);
        repolishWidget(m_pickSlotButtons[i]);
    }
}

void FloatingCommandCard::updateCommitEnabled() {
    const bool enabled = m_validationValid && m_invalidNumericKeys.isEmpty();
    if (m_okButton != nullptr) m_okButton->setEnabled(enabled);
    if (m_compactOkBtn != nullptr) m_compactOkBtn->setEnabled(enabled);
}

} // namespace TubeCAD::UI
