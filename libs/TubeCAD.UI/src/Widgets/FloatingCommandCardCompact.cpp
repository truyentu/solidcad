// libs/TubeCAD.UI/src/Widgets/FloatingCommandCardCompact.cpp
// Desktop UI Shell v2.1 (UI2-S4): Compact docked/draggable PropertyManager card,
// header OK/Cancel/Collapse, Selection Chips, Contextual Selection Intent, and Progressive Disclosure.
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include "FloatingCommandCardHelpers.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLayoutItem>
#include <QMouseEvent>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace TubeCAD::UI {

namespace {

constexpr uint32_t kBRepEdgeBit = 1u << 7;
constexpr uint32_t kBRepFaceBit = 1u << 11;
constexpr uint32_t kScanMeshBit = 1u << 13;

int currentChoiceIndex(QWidget* fieldWidget)
{
    if (!fieldWidget) return -1;
    if (auto* combo = qobject_cast<QComboBox*>(fieldWidget)) {
        return combo->currentIndex();
    }
    if (auto* group = fieldWidget->findChild<QButtonGroup*>()) {
        return group->checkedId();
    }
    return -1;
}

bool isEdgeOrFaceSlot(uint32_t mask, const QString& key, const QString& label)
{
    if (mask != 0U) {
        const bool hasBRep = ((mask & (kBRepEdgeBit | kBRepFaceBit)) != 0U);
        const bool isScan = ((mask & kScanMeshBit) != 0U);
        return hasBRep && !isScan;
    }
    const QString k = key.toLower();
    const QString l = label.toLower();
    if (k == QLatin1String("edges") || k == QLatin1String("openfaces") || k == QLatin1String("pickface") ||
        k == QLatin1String("faces")) {
        return true;
    }
    if (l.contains(QLatin1String("solid edge")) || l.contains(QLatin1String("solid face")) ||
        l.contains(QLatin1String("faces to remove"))) {
        return true;
    }
    return false;
}

} // namespace

void FloatingCommandCard::attachPickSlotChipHost(QWidget* wrap, QVBoxLayout* wrapLay)
{
    auto* chipsHost = new QWidget(wrap);
    chipsHost->setProperty("cardContainer", true);
    chipsHost->hide();
    if (wrapLay) wrapLay->addWidget(chipsHost);
    m_chipRowHosts.push_back(chipsHost);
}

void FloatingCommandCard::setupCompactChrome(QWidget* headerWidget)
{
    auto* headerLayout = qobject_cast<QHBoxLayout*>(headerWidget ? headerWidget->layout() : nullptr);
    if (!headerLayout) return;

    m_compactGrip = new QLabel(QStringLiteral("\u22EE\u22EE"), headerWidget);
    m_compactGrip->setObjectName(QStringLiteral("FloatingCommandCardGrip"));
    m_compactGrip->setCursor(Qt::OpenHandCursor);
    m_compactGrip->setToolTip(QStringLiteral("Drag card anywhere in viewport"));
    m_compactGrip->installEventFilter(this);
    m_titleLabel->installEventFilter(this);
    headerLayout->insertWidget(0, m_compactGrip);

    m_compactCollapseBtn = new QToolButton(headerWidget);
    m_compactCollapseBtn->setObjectName(QStringLiteral("FloatingCommandCardCollapse"));
    m_compactCollapseBtn->setText(QStringLiteral("\u2013"));
    m_compactCollapseBtn->setFixedSize(22, 22);
    m_compactCollapseBtn->setCursor(Qt::PointingHandCursor);
    m_compactCollapseBtn->setToolTip(QStringLiteral("Collapse / Expand card"));
    connect(m_compactCollapseBtn, &QToolButton::clicked, this, [this]() {
        setCollapsed(!m_collapsed);
    });

    m_compactOkBtn = new QToolButton(headerWidget);
    m_compactOkBtn->setObjectName(QStringLiteral("FloatingCommandCardCompactOk"));
    m_compactOkBtn->setText(QStringLiteral("\u2713"));
    m_compactOkBtn->setFixedSize(24, 22);
    m_compactOkBtn->setCursor(Qt::PointingHandCursor);
    m_compactOkBtn->setToolTip(QStringLiteral("Confirm (Enter)"));
    connect(m_compactOkBtn, &QToolButton::clicked, this, &FloatingCommandCard::commitRequested);

    m_compactCancelBtn = new QToolButton(headerWidget);
    m_compactCancelBtn->setObjectName(QStringLiteral("FloatingCommandCardCompactCancel"));
    m_compactCancelBtn->setText(QStringLiteral("\u2715"));
    m_compactCancelBtn->setFixedSize(22, 22);
    m_compactCancelBtn->setCursor(Qt::PointingHandCursor);
    m_compactCancelBtn->setToolTip(QStringLiteral("Cancel (Esc)"));
    connect(m_compactCancelBtn, &QToolButton::clicked, this, &FloatingCommandCard::cancelRequested);

    headerLayout->addWidget(m_compactCollapseBtn);
    headerLayout->addWidget(m_compactOkBtn);
    headerLayout->addWidget(m_compactCancelBtn);

    // Contextual Selection Intent strip (inserted directly below header)
    m_intentBar = new QWidget(this);
    m_intentBar->setObjectName(QStringLiteral("FloatingCommandCardIntentBar"));
    m_intentBar->setProperty("cardContainer", true);
    auto* intentLay = new QHBoxLayout(m_intentBar);
    intentLay->setContentsMargins(0, 0, 0, 0);
    intentLay->setSpacing(3);
    auto* intentLbl = new QLabel(QStringLiteral("Intent"), m_intentBar);
    intentLbl->setStyleSheet(QStringLiteral("font-size:10px; font-weight:700; opacity:0.78;"));
    intentLay->addWidget(intentLbl);

    static const char* kIntentLabels[3] = {"Single", "Tangent", "Loop"};
    for (int i = 0; i < 3; ++i) {
        auto* btn = new QToolButton(m_intentBar);
        btn->setObjectName(QStringLiteral("intentBtn_%1").arg(i));
        btn->setText(QString::fromLatin1(kIntentLabels[i]));
        btn->setCheckable(true);
        btn->setChecked(i == m_selectionIntentMode);
        btn->setProperty("segmentedToggle", true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(btn, &QToolButton::clicked, this, [this, i]() {
            setSelectionIntentMode(i);
        });
        m_intentBtns[i] = btn;
        intentLay->addWidget(btn, 1);
    }
    m_intentBar->hide();

    if (auto* rootLay = qobject_cast<QVBoxLayout*>(layout())) {
        rootLay->insertWidget(1, m_intentBar);
    }

    applyCompactChromeVisibility();
}

void FloatingCommandCard::setModernCompactMode(bool enabled)
{
    m_modernCompactMode = enabled;
    setProperty("compactMode", enabled);
    if (enabled) {
        setMinimumWidth(244);
        setMaximumWidth(252);
        if (auto* rootLay = qobject_cast<QVBoxLayout*>(layout())) {
            rootLay->setContentsMargins(9, 7, 9, 7);
            rootLay->setSpacing(5);
        }
        if (m_fieldsLayout) m_fieldsLayout->setSpacing(4);
    } else {
        setMinimumWidth(268);
        setMaximumWidth(308);
        if (auto* rootLay = qobject_cast<QVBoxLayout*>(layout())) {
            rootLay->setContentsMargins(12, 10, 12, 10);
            rootLay->setSpacing(8);
        }
        if (m_fieldsLayout) m_fieldsLayout->setSpacing(6);
    }
    applyCompactChromeVisibility();
    updateContextualSelectionIntent();
    applyProgressiveDisclosure();
    syncCompactMetricsVisibility();
    Detail::repolishWidget(this);
    adjustSize();
}

void FloatingCommandCard::applyCompactChromeVisibility()
{
    const bool c = m_modernCompactMode;
    if (m_compactGrip) m_compactGrip->setVisible(c);
    if (m_compactCollapseBtn) m_compactCollapseBtn->setVisible(c);
    if (m_compactOkBtn) m_compactOkBtn->setVisible(c);
    if (m_compactCancelBtn) m_compactCancelBtn->setVisible(c);
    if (m_closeButton) m_closeButton->setVisible(!c);
    if (m_footerHost) m_footerHost->setVisible(!c && !m_collapsed);
}

void FloatingCommandCard::setCollapsed(bool collapsed)
{
    if (m_collapsed == collapsed) return;
    m_collapsed = collapsed;
    if (m_compactCollapseBtn) {
        m_compactCollapseBtn->setText(collapsed ? QStringLiteral("+") : QStringLiteral("\u2013"));
        m_compactCollapseBtn->setToolTip(collapsed
            ? QStringLiteral("Expand card")
            : QStringLiteral("Collapse card"));
    }
    if (m_fieldsScrollArea) m_fieldsScrollArea->setVisible(!collapsed);
    if (m_validationBanner) {
        m_validationBanner->setVisible(!collapsed && !m_validationBanner->text().isEmpty());
    }
    if (m_footerHost) m_footerHost->setVisible(!m_modernCompactMode && !collapsed);
    updateContextualSelectionIntent();
    syncCompactMetricsVisibility();
    if (QLayout* lay = layout()) lay->activate();
    adjustSize();
    emit collapsedChanged(m_collapsed);
}

void FloatingCommandCard::setSelectionChips(int slotIndex, const QStringList& labels)
{
    if (slotIndex < 0 || slotIndex >= static_cast<int>(m_chipRowHosts.size())) return;
    QWidget* host = m_chipRowHosts[static_cast<std::size_t>(slotIndex)];
    if (!host) return;

    if (QLayout* oldLay = host->layout()) {
        std::function<void(QLayout*)> clearLayoutRecursive = [&](QLayout* lay) {
            while (QLayoutItem* it = lay->takeAt(0)) {
                if (QLayout* sub = it->layout()) clearLayoutRecursive(sub);
                if (QWidget* w = it->widget()) { w->hide(); w->deleteLater(); }
                delete it;
            }
        };
        clearLayoutRecursive(oldLay);
        delete oldLay;
    }

    if (labels.isEmpty()) {
        host->hide();
        if (m_fieldsLayout) m_fieldsLayout->activate();
        if (m_fieldsScrollArea) m_fieldsScrollArea->updateGeometry();
        if (QLayout* rl = layout()) rl->activate();
        adjustSize();
        return;
    }

    auto* vLay = new QVBoxLayout(host);
    vLay->setContentsMargins(0, 2, 0, 0);
    vLay->setSpacing(3);

    QHBoxLayout* rowLay = nullptr;
    for (int i = 0; i < labels.size(); ++i) {
        if (i % 2 == 0) {
            rowLay = new QHBoxLayout();
            rowLay->setContentsMargins(0, 0, 0, 0);
            rowLay->setSpacing(3);
            vLay->addLayout(rowLay);
        }
        auto* chip = new QToolButton(host);
        chip->setObjectName(QStringLiteral("selectionChip_%1_%2").arg(slotIndex).arg(i));
        chip->setProperty("selectionChip", true);
        chip->setText(QStringLiteral("%1 \u00D7").arg(labels[i]));
        chip->setToolTip(QStringLiteral("Click to remove %1").arg(labels[i]));
        chip->setCursor(Qt::PointingHandCursor);
        chip->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        connect(chip, &QToolButton::clicked, this, [this, slotIndex, i]() {
            emit selectionChipRemoved(slotIndex, i);
        });
        rowLay->addWidget(chip);
    }
    if (rowLay) rowLay->addStretch(1);
    host->show();
    if (m_fieldsLayout) m_fieldsLayout->activate();
    if (m_fieldsScrollArea) m_fieldsScrollArea->updateGeometry();
    if (QLayout* rl = layout()) rl->activate();
    adjustSize();
}

void FloatingCommandCard::setSelectionIntentMode(int mode)
{
    const int clamped = std::clamp(mode, 0, 2);
    const bool changed = (clamped != m_selectionIntentMode);
    m_selectionIntentMode = clamped;
    for (int i = 0; i < 3; ++i) {
        if (m_intentBtns[i]) m_intentBtns[i]->setChecked(i == clamped);
    }
    if (changed) emit selectionIntentChanged(m_selectionIntentMode);
}

bool FloatingCommandCard::isSelectionIntentVisible() const
{
    return m_intentBar != nullptr && !m_intentBar->isHidden();
}

void FloatingCommandCard::updateContextualSelectionIntent()
{
    syncSecondaryActionState();
    if (!m_intentBar) return;
    bool showIntent = false;
    if (m_modernCompactMode && !m_collapsed &&
        m_activePickSlot >= 0 && m_activePickSlot < static_cast<int>(m_pickSlotMasks.size())) {
        const auto idx = static_cast<std::size_t>(m_activePickSlot);
        showIntent = isEdgeOrFaceSlot(m_pickSlotMasks[idx], m_pickSlotKeys[idx], m_pickSlotLabels[idx]);
    }
    m_intentBar->setVisible(showIntent);
}

void FloatingCommandCard::rebuildTabBarForSchema(const TubeCAD::App::PropertySchema& schema)
{
    m_tabNames.clear();
    m_fieldTabGroups.clear();
    m_activeTabIndex = 0;

    for (const auto& field : schema.fields) {
        std::visit([this](const auto& item) {
            using FieldT = std::decay_t<decltype(item)>;
            if constexpr (!std::is_same_v<FieldT, TubeCAD::App::LiveMetricBanner>) {
                if (!item.tabGroup.isEmpty()) {
                    m_fieldTabGroups.insert(item.key, item.tabGroup);
                    if (!m_tabNames.contains(item.tabGroup)) m_tabNames.append(item.tabGroup);
                }
            }
        }, field);
    }

    if (m_tabNames.size() < 2) {
        if (m_tabBarHost) m_tabBarHost->hide();
        return;
    }

    if (!m_tabBarHost) {
        m_tabBarHost = new QWidget(this);
        m_tabBarHost->setObjectName(QStringLiteral("FloatingCommandCardTabBar"));
        m_tabBarHost->setProperty("cardContainer", true);
        auto* lay = new QHBoxLayout(m_tabBarHost);
        lay->setContentsMargins(0, 2, 0, 2);
        lay->setSpacing(4);
        if (auto* root = qobject_cast<QVBoxLayout*>(layout())) {
            const int scrollIdx = m_fieldsScrollArea ? root->indexOf(m_fieldsScrollArea) : -1;
            if (scrollIdx >= 0) root->insertWidget(scrollIdx, m_tabBarHost);
            else root->addWidget(m_tabBarHost);
        }
    }

    auto* tabLay = qobject_cast<QHBoxLayout*>(m_tabBarHost->layout());
    while (tabLay && tabLay->count() > 0) {
        QLayoutItem* it = tabLay->takeAt(0);
        if (QWidget* w = it->widget()) { w->disconnect(this); w->deleteLater(); }
        delete it;
    }
    for (int i = 0; i < m_tabNames.size(); ++i) {
        QString tabLabel = m_tabNames[i];
        tabLabel.replace(QLatin1Char('&'), QStringLiteral("&&"));
        auto* btn = new QPushButton(tabLabel, m_tabBarHost);
        btn->setObjectName(QStringLiteral("CardTab_%1").arg(i));
        btn->setCheckable(true);
        btn->setChecked(i == 0);
        btn->setMinimumHeight(24);
        btn->setProperty("segmentedToggle", true);
        connect(btn, &QPushButton::clicked, this, [this, i]() { setActiveTabIndex(i); });
        if (tabLay) tabLay->addWidget(btn, 1);
    }
    m_tabBarHost->setVisible(!m_collapsed);
}

void FloatingCommandCard::setActiveTabIndex(int index)
{
    if (m_tabNames.size() < 2) return;
    m_activeTabIndex = std::clamp(index, 0, static_cast<int>(m_tabNames.size()) - 1);
    if (m_tabBarHost) {
        const auto btns = m_tabBarHost->findChildren<QPushButton*>();
        for (int i = 0; i < btns.size(); ++i) {
            const QSignalBlocker blk(btns[i]);
            btns[i]->setChecked(i == m_activeTabIndex);
        }
    }
    applyProgressiveDisclosure();
    if (m_fieldsLayout) m_fieldsLayout->activate();
    if (m_fieldsScrollArea) m_fieldsScrollArea->updateGeometry();
    adjustSize();
}

void FloatingCommandCard::applyTabFiltering()
{
    if (m_tabNames.size() < 2 || m_activeTabIndex < 0 || m_activeTabIndex >= m_tabNames.size()) return;
    const QString activeTab = m_tabNames[m_activeTabIndex];
    for (auto it = m_fieldTabGroups.cbegin(); it != m_fieldTabGroups.cend(); ++it) {
        if (QWidget* row = m_fieldRows.value(it.key(), m_fieldWidgets.value(it.key(), nullptr))) {
            if (it.value() != activeTab) row->setVisible(false);
        }
    }
}

void FloatingCommandCard::applyProgressiveDisclosure()
{
    if (m_tabNames.size() >= 2) {
        for (auto it = m_fieldRows.cbegin(); it != m_fieldRows.cend(); ++it) {
            if (it.value()) it.value()->setVisible(true);
        }
    }

    if (m_commandId == QLatin1String("part.hole_wizard")) {
        const auto* throughChk = qobject_cast<QCheckBox*>(m_fieldWidgets.value(QStringLiteral("throughAll"), nullptr));
        QWidget* posModeW = m_fieldWidgets.value(QStringLiteral("positionMode"), nullptr);
        const int posModeIdx = posModeW ? currentChoiceIndex(posModeW) : 0;
        if (QWidget* r = m_fieldRows.value(QStringLiteral("depthMm"), nullptr)) {
            r->setVisible(!(throughChk && throughChk->isChecked()));
        }
        const bool isTwoEdge = (posModeIdx == 1);
        const bool isSketch = (posModeIdx == 2);
        for (const QString& k : {QStringLiteral("edge1"), QStringLiteral("edge2"),
                                 QStringLiteral("edgeDist1Mm"), QStringLiteral("edgeDist2Mm"),
                                 QStringLiteral("flipEdge1"), QStringLiteral("flipEdge2")}) {
            if (QWidget* r = m_fieldRows.value(k, nullptr)) r->setVisible(isTwoEdge);
        }
        if (QWidget* r = m_fieldRows.value(QStringLiteral("multiPointMode"), nullptr)) {
            r->setVisible(posModeIdx == 0);
        }
        if (QWidget* r = m_fieldRows.value(QStringLiteral("editPositionsSketch"), nullptr)) {
            r->setVisible(isSketch || posModeIdx == 0);
        }
    }

    if (!m_modernCompactMode) {
        applyTabFiltering();
        return;
    }

    if (auto* ovChk = qobject_cast<QCheckBox*>(m_fieldWidgets.value(QStringLiteral("overrideLocal"), nullptr))) {
        if (QWidget* r = m_fieldRows.value(QStringLiteral("localKFactor"), nullptr)) r->setVisible(ovChk->isChecked());
    }
    if (m_commandId == QLatin1String("sheet.edge_flange")) {
        if (QWidget* ecW = m_fieldWidgets.value(QStringLiteral("endCondition"), nullptr)) {
            if (QWidget* r = m_fieldRows.value(QStringLiteral("weldGapMm"), nullptr)) r->setVisible(currentChoiceIndex(ecW) == 3);
        }
        if (auto* amChk = qobject_cast<QCheckBox*>(m_fieldWidgets.value(QStringLiteral("autoMiter"), nullptr))) {
            if (QWidget* r = m_fieldRows.value(QStringLiteral("miterGapMm"), nullptr)) r->setVisible(amChk->isChecked());
        }
    }

    if (auto* tabCheck = qobject_cast<QCheckBox*>(m_fieldWidgets.value(QStringLiteral("addTabAndSlot"), nullptr))) {
        const bool showTab = tabCheck->isChecked();
        if (QWidget* r = m_fieldRows.value(QStringLiteral("tabWidthMm"), nullptr)) r->setVisible(showTab);
        if (QWidget* r = m_fieldRows.value(QStringLiteral("tabClearanceMm"), nullptr)) r->setVisible(showTab);
    }

    if (QWidget* dirWidget = m_fieldWidgets.value(QStringLiteral("direction"), nullptr)) {
        if (QWidget* insetRow = m_fieldRows.value(QStringLiteral("insetMm"), nullptr)) {
            insetRow->setVisible(currentChoiceIndex(dirWidget) == 2);
        }
    }

    QWidget* patternModeW = m_fieldWidgets.value(QStringLiteral("patternMode"), nullptr);
    if (!patternModeW && m_commandId == QLatin1String("part.pattern_3d")) {
        patternModeW = m_fieldWidgets.value(QStringLiteral("mode"), nullptr);
    }
    if (patternModeW) {
        const bool isMirror = (currentChoiceIndex(patternModeW) == 0);
        if (QWidget* r = m_fieldRows.value(QStringLiteral("count"), nullptr)) r->setVisible(!isMirror);
        if (QWidget* r = m_fieldRows.value(QStringLiteral("spacingMm"), nullptr)) r->setVisible(!isMirror);
    }

    if (m_commandId == QLatin1String("part.extrude") || m_commandId == QLatin1String("part.cut_extrude")) {
        QWidget* cutEndW = m_fieldWidgets.value(QStringLiteral("cutEndCondition"), nullptr);
        QWidget* dirW = m_fieldWidgets.value(QStringLiteral("direction"), nullptr);
        const auto* thinChk = qobject_cast<QCheckBox*>(m_fieldWidgets.value(QStringLiteral("thinEnabled"), nullptr));
        QWidget* thinModeW = m_fieldWidgets.value(QStringLiteral("thinMode"), nullptr);
        const int cutEndIdx = cutEndW ? currentChoiceIndex(cutEndW) : 0;
        const int dirIdx = dirW ? currentChoiceIndex(dirW) : 0;
        const bool isUpTo = (dirIdx >= 3);
        const bool isThrough = (cutEndW != nullptr && cutEndIdx > 0);
        if (QWidget* r = m_fieldRows.value(QStringLiteral("direction"), nullptr)) r->setVisible(!isThrough);
        if (QWidget* r = m_fieldRows.value(QStringLiteral("depth"), nullptr)) r->setVisible(!isThrough && !isUpTo);
        if (QWidget* r = m_fieldRows.value(QStringLiteral("depth2"), nullptr)) r->setVisible(!isThrough && dirIdx == 2);
        if (QWidget* r = m_fieldRows.value(QStringLiteral("weldGapMm"), nullptr)) r->setVisible(isUpTo);
        const bool showThin = thinChk && thinChk->isChecked();
        if (QWidget* r = m_fieldRows.value(QStringLiteral("thinMode"), nullptr)) r->setVisible(showThin);
        if (QWidget* r = m_fieldRows.value(QStringLiteral("thinThicknessMm"), nullptr)) r->setVisible(showThin);
        if (QWidget* r = m_fieldRows.value(QStringLiteral("thinThickness2Mm"), nullptr)) {
            r->setVisible(showThin && thinModeW && currentChoiceIndex(thinModeW) == 2);
        }
    }
    applyTabFiltering();
}

void FloatingCommandCard::syncCompactMetricsVisibility()
{
    if (!m_liveMetricsContainer) return;
    const bool hasMetrics = m_liveMetricsLayout && m_liveMetricsLayout->count() > 0;
    if (m_collapsed || !hasMetrics) {
        m_liveMetricsContainer->setVisible(false);
        syncSecondaryActionState();
        return;
    }
    // Deduplicate error banners in compact mode: validation banner already shows the error
    if (m_modernCompactMode && !m_validationValid &&
        m_validationBanner && !m_validationBanner->text().isEmpty()) {
        m_liveMetricsContainer->setVisible(false);
        syncSecondaryActionState();
        return;
    }
    m_liveMetricsContainer->setVisible(true);
    syncSecondaryActionState();
}

QString FloatingCommandCard::formatValidationLine(const QString& code, const QString& message) const
{
    if (!m_modernCompactMode) {
        return code.isEmpty() ? message : QStringLiteral("[%1] %2").arg(code, message);
    }
    static const QRegularExpression kPrefixRe(QStringLiteral(R"(^\s*\[[A-Z0-9_]+\]\s*)"));
    QString clean = message;
    clean.remove(kPrefixRe);
    clean = clean.trimmed();
    return clean.isEmpty() ? message : clean;
}

bool FloatingCommandCard::eventFilter(QObject* watched, QEvent* event)
{
    if (m_modernCompactMode && event && (watched == m_compactGrip || watched == m_titleLabel)) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton && parentWidget()) {
                m_draggingCard = true;
                m_dragOffset = mapToParent(me->position().toPoint()) - pos();
                if (m_compactGrip) m_compactGrip->setCursor(Qt::ClosedHandCursor);
                raise();
                return true;
            }
        } else if (event->type() == QEvent::MouseMove && m_draggingCard) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (QWidget* parent = parentWidget()) {
                const QPoint pPos = mapToParent(me->position().toPoint()) - m_dragOffset;
                const int maxX = std::max(8, parent->width() - width() - 8);
                const int maxY = std::max(8, parent->height() - height() - 8);
                move(std::clamp(pPos.x(), 8, maxX), std::clamp(pPos.y(), 8, maxY));
                m_userDragged = true;
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease && m_draggingCard) {
            m_draggingCard = false;
            if (m_compactGrip) m_compactGrip->setCursor(Qt::OpenHandCursor);
            return true;
        }
    }
    return QFrame::eventFilter(watched, event);
}

} // namespace TubeCAD::UI
