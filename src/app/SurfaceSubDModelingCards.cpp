// src/app/SurfaceSubDModelingCards.cpp
#include "SurfaceSubDModelingCards.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>

namespace TubeCAD::AppShell {
namespace {

void hideHostBreadcrumbs(QWidget* host)
{
    if (!host) return;
    for (QWidget* w : host->findChildren<QWidget*>()) {
        if (w && w->isVisible() &&
            QLatin1String(w->metaObject()->className()).contains(QLatin1String("SelectionBreadcrumbBar"))) {
            w->hide();
        }
    }
}

} // namespace

SurfaceSubDModelingCards::SurfaceSubDModelingCards(QWidget* viewportHost, QObject* parent)
    : QObject(parent)
    , m_host(viewportHost)
{}

void SurfaceSubDModelingCards::styleCard(QFrame* card)
{
    if (!card) return;
    if (m_darkSky) {
        card->setStyleSheet(QStringLiteral(
            "QFrame#SurfaceModelingCard { background:#1E242E; border:1px solid #3B4657; border-radius:8px; }"
            "QLabel { color:#E2E8F0; font-size:8.5pt; background:transparent; }"
            "QLabel#CardTitle { color:#5EEAD4; font-weight:700; font-size:9.5pt; background:transparent; }"
            "QLabel#CardMetric { background:#134E4A; color:#99F6E4; border:1px solid #14B8A6; border-radius:5px; padding:4px 6px; font-size:8pt; }"
            "QTabWidget::pane { border:1px solid #353F4F; background:#191E26; border-radius:4px; }"
            "QTabBar::tab { background:#27303E; color:#94A3B8; padding:4px 10px; border-top-left-radius:4px; border-top-right-radius:4px; font-size:8pt; font-weight:600; }"
            "QTabBar::tab:selected { background:#0F766E; color:#FFFFFF; }"
            "QPushButton { background:#27303E; color:#E2E8F0; border:1px solid #475569; border-radius:5px; padding:4px 9px; font-size:8.5pt; }"
            "QPushButton#PrimaryBtn { background:#0D9488; color:#FFFFFF; border:1px solid #14B8A6; font-weight:700; }"
            "QPushButton#PrimaryBtn:hover { background:#0F766E; }"
            "QComboBox, QDoubleSpinBox { background:#11161D; color:#F8FAFC; border:1px solid #475569; border-radius:4px; padding:2px 6px; }"
            "QComboBox::drop-down { border:none; width:18px; background:transparent; }"
            "QComboBox::down-arrow { image:url(:/icons/fusion/chevron_down_dark.png); width:10px; height:10px; border:none; }"
            "QComboBox QAbstractItemView { background:#11161D; color:#F8FAFC; border:1px solid #475569; selection-background-color:#0284C7; }"
            "QCheckBox { color:#CBD5E1; font-size:8.5pt; background:transparent; }"));
    } else {
        card->setStyleSheet(QStringLiteral(
            "QFrame#SurfaceModelingCard { background:#FFFFFF; border:1px solid #CBD5E1; border-radius:8px; }"
            "QLabel { color:#1E293B; font-size:8.5pt; background:transparent; }"
            "QLabel#CardTitle { color:#0F766E; font-weight:700; font-size:9.5pt; background:transparent; }"
            "QLabel#CardMetric { background:#F0FDFA; color:#0F766E; border:1px solid #5EEAD4; border-radius:5px; padding:4px 6px; font-size:8pt; }"
            "QTabWidget::pane { border:1px solid #CBD5E1; background:#F8FAFC; border-radius:4px; }"
            "QTabBar::tab { background:#E2E8F0; color:#475569; padding:4px 10px; border-top-left-radius:4px; border-top-right-radius:4px; font-size:8pt; font-weight:600; }"
            "QTabBar::tab:selected { background:#0D9488; color:#FFFFFF; }"
            "QPushButton { background:#F1F5F9; color:#1E293B; border:1px solid #CBD5E1; border-radius:5px; padding:4px 9px; font-size:8.5pt; }"
            "QPushButton#PrimaryBtn { background:#0D9488; color:#FFFFFF; border:1px solid #0F766E; font-weight:700; }"
            "QPushButton#PrimaryBtn:hover { background:#0F766E; }"
            "QComboBox, QDoubleSpinBox { background:#FFFFFF; color:#0F172A; border:1px solid #CBD5E1; border-radius:4px; padding:2px 6px; }"
            "QComboBox::drop-down { border:none; width:18px; background:transparent; }"
            "QComboBox::down-arrow { image:url(:/icons/fusion/chevron_down_light.png); width:10px; height:10px; border:none; }"
            "QComboBox QAbstractItemView { background:#FFFFFF; color:#0F172A; border:1px solid #CBD5E1; selection-background-color:#DBEAFE; selection-color:#0F172A; }"
            "QCheckBox { color:#334155; font-size:8.5pt; background:transparent; }"));
    }
}

void SurfaceSubDModelingCards::ensureSmartRoiCard()
{
    if (m_roiCard || !m_host) return;
    m_roiCard = new QFrame(m_host);
    m_roiCard->setObjectName(QStringLiteral("SurfaceModelingCard"));
    m_roiCard->setAttribute(Qt::WA_StyledBackground, true);
    m_roiCard->setFixedWidth(262);

    auto* lay = new QVBoxLayout(m_roiCard);
    lay->setContentsMargins(10, 8, 10, 10);
    lay->setSpacing(6);

    auto* hdr = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("Smart Scan ROI"), m_roiCard);
    title->setObjectName(QStringLiteral("CardTitle"));
    auto* closeBtn = new QPushButton(QStringLiteral("\u00D7"), m_roiCard);
    closeBtn->setFixedSize(22, 22);
    closeBtn->setStyleSheet(QStringLiteral("padding: 0px; font-size: 11pt; font-weight: 700;"));
    connect(closeBtn, &QPushButton::clicked, this, [this]() { hideAllCards(); emit cardClosed(); });
    hdr->addWidget(title, 1);
    hdr->addWidget(closeBtn);
    lay->addLayout(hdr);

    m_roiModeCombo = new QComboBox(m_roiCard);
    m_roiModeCombo->addItems({QStringLiteral("Box Crop"), QStringLiteral("Lasso Frustum"),
                              QStringLiteral("Plane Cut"), QStringLiteral("Curved Wand (Tol inf)")});
    m_roiModeCombo->setCurrentIndex(1);
    lay->addWidget(m_roiModeCombo);

    auto* angRow = new QHBoxLayout();
    angRow->addWidget(new QLabel(QStringLiteral("Curved Step:"), m_roiCard));
    m_roiDihedralSpin = new QDoubleSpinBox(m_roiCard);
    m_roiDihedralSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_roiDihedralSpin->setRange(4.0, 60.0);
    m_roiDihedralSpin->setValue(18.0);
    m_roiDihedralSpin->setSuffix(QStringLiteral(" deg"));
    angRow->addWidget(m_roiDihedralSpin, 1);
    lay->addLayout(angRow);

    m_roiAntiBleedChk = new QCheckBox(QStringLiteral("Anti-Bleed Front-Only Camera"), m_roiCard);
    m_roiAntiBleedChk->setChecked(true);
    lay->addWidget(m_roiAntiBleedChk);

    m_roiFillPinholesChk = new QCheckBox(QStringLiteral("Fill Pinholes (<= 30 edges)"), m_roiCard);
    m_roiFillPinholesChk->setChecked(true);
    lay->addWidget(m_roiFillPinholesChk);

    m_roiKeepHolesChk = new QCheckBox(QStringLiteral("Keep Selected Mounting Holes"), m_roiCard);
    m_roiKeepHolesChk->setChecked(true);
    lay->addWidget(m_roiKeepHolesChk);

    m_roiSummaryLabel = new QLabel(QStringLiteral("Zero-copy ScanBvh ready"), m_roiCard);
    m_roiSummaryLabel->setObjectName(QStringLiteral("CardMetric"));
    m_roiSummaryLabel->setWordWrap(true);
    lay->addWidget(m_roiSummaryLabel);

    auto* btnRow = new QHBoxLayout();
    auto* applyBtn = new QPushButton(QStringLiteral("Apply ROI"), m_roiCard);
    applyBtn->setObjectName(QStringLiteral("ApplyRoiBtn"));
    auto* chainBtn = new QPushButton(QStringLiteral("Apply && Auto-Quad"), m_roiCard);
    chainBtn->setObjectName(QStringLiteral("PrimaryBtn"));
    connect(applyBtn, &QPushButton::clicked, this, [this]() {
        emit smartRoiApplyRequested(m_roiModeCombo->currentIndex(), m_roiDihedralSpin->value(),
                                    m_roiAntiBleedChk->isChecked(), m_roiFillPinholesChk->isChecked(),
                                    m_roiKeepHolesChk->isChecked(), false);
    });
    connect(chainBtn, &QPushButton::clicked, this, [this]() {
        emit smartRoiApplyRequested(m_roiModeCombo->currentIndex(), m_roiDihedralSpin->value(),
                                    m_roiAntiBleedChk->isChecked(), m_roiFillPinholesChk->isChecked(),
                                    m_roiKeepHolesChk->isChecked(), true);
    });
    btnRow->addWidget(applyBtn);
    btnRow->addWidget(chainBtn, 1);
    lay->addLayout(btnRow);

    styleCard(m_roiCard);
    m_roiCard->hide();
}

void SurfaceSubDModelingCards::ensureFlattenPinCard()
{
    if (m_flatPinCard || !m_host) return;
    m_flatPinCard = new QFrame(m_host);
    m_flatPinCard->setObjectName(QStringLiteral("SurfaceModelingCard"));
    m_flatPinCard->setAttribute(Qt::WA_StyledBackground, true);
    m_flatPinCard->setFixedWidth(268);

    auto* lay = new QVBoxLayout(m_flatPinCard);
    lay->setContentsMargins(10, 8, 10, 10);
    lay->setSpacing(6);

    auto* hdr = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("Flatten / Pin / CAD Match"), m_flatPinCard);
    title->setObjectName(QStringLiteral("CardTitle"));
    auto* closeBtn = new QPushButton(QStringLiteral("\u00D7"), m_flatPinCard);
    closeBtn->setFixedSize(22, 22);
    closeBtn->setStyleSheet(QStringLiteral("padding: 0px; font-size: 11pt; font-weight: 700;"));
    connect(closeBtn, &QPushButton::clicked, this, [this]() { hideAllCards(); emit cardClosed(); });
    hdr->addWidget(title, 1);
    hdr->addWidget(closeBtn);
    lay->addLayout(hdr);

    m_flatPinTabs = new QTabWidget(m_flatPinCard);

    // Tab 1: Flatten (SubDFlatPad <= 0.01 mm)
    auto* tFlat = new QWidget(m_flatPinTabs);
    auto* tFlatLay = new QVBoxLayout(tFlat);
    tFlatLay->setSpacing(6);
    m_flatPlaneCombo = new QComboBox(tFlat);
    m_flatPlaneCombo->addItems({QStringLiteral("Best-Fit Plane"), QStringLiteral("World X"),
                                QStringLiteral("World Y"), QStringLiteral("World Z")});
    tFlatLay->addWidget(m_flatPlaneCombo);
    m_flatTagChk = new QCheckBox(QStringLiteral("Tag as TopoRole::SubDFlatPad"), tFlat);
    m_flatTagChk->setChecked(true);
    tFlatLay->addWidget(m_flatTagChk);
    m_flatStatusLabel = new QLabel(QStringLiteral("Limit flatness target <= 0.010 mm"), tFlat);
    m_flatStatusLabel->setObjectName(QStringLiteral("CardMetric"));
    tFlatLay->addWidget(m_flatStatusLabel);
    auto* flatBtn = new QPushButton(QStringLiteral("Flatten Selected Faces"), tFlat);
    flatBtn->setObjectName(QStringLiteral("PrimaryBtn"));
    connect(flatBtn, &QPushButton::clicked, this, [this]() {
        emit flattenApplyRequested(m_flatPlaneCombo->currentIndex(), m_flatTagChk->isChecked());
    });
    tFlatLay->addWidget(flatBtn);
    m_flatPinTabs->addTab(tFlat, QStringLiteral("Flatten"));

    // Tab 2: Pin (Purple) / Free-Pull (Cyan)
    auto* tPin = new QWidget(m_flatPinTabs);
    auto* tPinLay = new QVBoxLayout(tPin);
    tPinLay->setSpacing(6);
    auto* zRow = new QHBoxLayout();
    auto* pinBtn = new QPushButton(QStringLiteral("Pin (Purple)"), tPin);
    pinBtn->setObjectName(QStringLiteral("PrimaryBtn"));
    auto* freeBtn = new QPushButton(QStringLiteral("Free-Pull"), tPin);
    auto* clrBtn = new QPushButton(QStringLiteral("Clear"), tPin);
    connect(pinBtn, &QPushButton::clicked, this, [this]() { emit zoneBrushModeRequested(0); });
    connect(freeBtn, &QPushButton::clicked, this, [this]() { emit zoneBrushModeRequested(1); });
    connect(clrBtn, &QPushButton::clicked, this, [this]() { emit zoneBrushModeRequested(2); });
    zRow->addWidget(pinBtn);
    zRow->addWidget(freeBtn);
    zRow->addWidget(clrBtn);
    tPinLay->addLayout(zRow);
    m_pinSummaryLabel = new QLabel(QStringLiteral("Pin: 0v · Free-Pull: 0v"), tPin);
    m_pinSummaryLabel->setObjectName(QStringLiteral("CardMetric"));
    m_pinSummaryLabel->setWordWrap(true);
    tPinLay->addWidget(m_pinSummaryLabel);
    m_flatPinTabs->addTab(tPin, QStringLiteral("Pin / Free-Pull"));

    // Tab 3: CAD Match (G0/G1 & Delete & Knit)
    auto* tMatch = new QWidget(m_flatPinTabs);
    auto* tMatchLay = new QVBoxLayout(tMatch);
    tMatchLay->setSpacing(6);
    m_cadG1Chk = new QCheckBox(QStringLiteral("Enforce G1 Tangent (<= 1.0 deg)"), tMatch);
    m_cadG1Chk->setChecked(true);
    m_cadKnitChk = new QCheckBox(QStringLiteral("Delete && Knit (WARN_CAD_MATCH_GAP guard)"), tMatch);
    m_cadKnitChk->setChecked(false);
    tMatchLay->addWidget(m_cadG1Chk);
    tMatchLay->addWidget(m_cadKnitChk);
    auto* matchBtn = new QPushButton(QStringLiteral("Match Border to CAD"), tMatch);
    matchBtn->setObjectName(QStringLiteral("PrimaryBtn"));
    connect(matchBtn, &QPushButton::clicked, this, [this]() {
        emit cadMatchApplyRequested(m_cadG1Chk->isChecked(), m_cadKnitChk->isChecked());
    });
    tMatchLay->addWidget(matchBtn);
    m_flatPinTabs->addTab(tMatch, QStringLiteral("CAD Match"));

    lay->addWidget(m_flatPinTabs);
    styleCard(m_flatPinCard);
    m_flatPinCard->hide();
}

void SurfaceSubDModelingCards::showSmartRoiCard(int scanTriangleCount)
{
    hideAllCards();
    hideHostBreadcrumbs(m_host);
    ensureSmartRoiCard();
    if (!m_roiCard) return;
    if (m_roiSummaryLabel) {
        m_roiSummaryLabel->setText(scanTriangleCount > 0
            ? QStringLiteral("Scan active: %1 tris (zero-copy BVH)").arg(scanTriangleCount)
            : QStringLiteral("Load STL scan or adjust ROI parameters"));
    }
    m_roiCard->adjustSize();
    repositionInHost();
    m_roiCard->show();
    m_roiCard->raise();
}

void SurfaceSubDModelingCards::showFlattenPinMatchCard(int pinCount, int freePullCount, double lastFlatnessMm)
{
    hideAllCards();
    hideHostBreadcrumbs(m_host);
    ensureFlattenPinCard();
    if (!m_flatPinCard) return;
    if (m_pinSummaryLabel) {
        m_pinSummaryLabel->setText(QStringLiteral("Pin Zone: %1v (Fit OEM <= 0.15 mm)\nFree-Pull: %2v (Exempt ShrinkWrap)")
            .arg(pinCount).arg(freePullCount));
    }
    if (m_flatStatusLabel && lastFlatnessMm > 0.0) {
        m_flatStatusLabel->setText(QStringLiteral("Last SubDFlatPad: %1 mm (<= 0.010 mm)").arg(lastFlatnessMm, 0, 'f', 4));
    }
    m_flatPinCard->adjustSize();
    repositionInHost();
    m_flatPinCard->show();
    m_flatPinCard->raise();
}

void SurfaceSubDModelingCards::showSubDContextMenu(const QPoint& globalPos, bool hasSelection, bool hasSymmetry)
{
    QMenu menu(m_host);
    auto addAct = [&](const QString& label, const QString& key, bool enabled = true) {
        QAction* act = menu.addAction(label);
        act->setEnabled(enabled);
        connect(act, &QAction::triggered, this, [this, key]() { emit rmbActionTriggered(key); });
    };
    addAct(QStringLiteral("Select Edge Loop"), QStringLiteral("select_loop"), hasSelection);
    addAct(QStringLiteral("Select Edge Ring"), QStringLiteral("select_ring"), hasSelection);
    menu.addSeparator();
    addAct(QStringLiteral("Subdivide Selection"), QStringLiteral("subdivide"), true);
    addAct(QStringLiteral("Dissolve (Ctrl+Del)"), QStringLiteral("dissolve"), hasSelection);
    addAct(QStringLiteral("Delete (Del)"), QStringLiteral("delete"), hasSelection);
    menu.addSeparator();
    addAct(QStringLiteral("Auto-Fade Dart Tips (10->3->1->0)"), QStringLiteral("autofade_darts"), true);
    addAct(QStringLiteral("Flip Normals"), QStringLiteral("flip_normals"), true);
    addAct(hasSymmetry ? QStringLiteral("Disable Symmetry (Keep Both Halves)")
                       : QStringLiteral("Enable Live Symmetry [M]"), QStringLiteral("toggle_symmetry"), true);
    menu.exec(globalPos);
}

void SurfaceSubDModelingCards::hideAllCards()
{
    if (m_roiCard) m_roiCard->hide();
    if (m_flatPinCard) m_flatPinCard->hide();
}

bool SurfaceSubDModelingCards::hasVisibleCard() const noexcept
{
    return (m_roiCard && m_roiCard->isVisible()) || (m_flatPinCard && m_flatPinCard->isVisible());
}

void SurfaceSubDModelingCards::repositionInHost()
{
    if (!m_host) return;
    const QPoint topLeft(12, 52);
    if (m_roiCard) m_roiCard->move(topLeft);
    if (m_flatPinCard) m_flatPinCard->move(topLeft);
}

void SurfaceSubDModelingCards::applyTheme(bool darkSky)
{
    m_darkSky = darkSky;
    styleCard(m_roiCard);
    styleCard(m_flatPinCard);
}

} // namespace TubeCAD::AppShell
