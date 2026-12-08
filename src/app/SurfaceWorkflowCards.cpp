// src/app/SurfaceWorkflowCards.cpp
#include "SurfaceWorkflowCards.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

namespace TubeCAD::AppShell {
namespace {

QVBoxLayout* createCardShell(QWidget* host, int widthPx, const QString& titleText,
                             QPointer<QFrame>& outCard, const std::function<void()>& onClose)
{
    outCard = new QFrame(host);
    outCard->setObjectName(QStringLiteral("SurfaceWorkflowCard"));
    outCard->setAttribute(Qt::WA_StyledBackground, true);
    outCard->setFixedWidth(widthPx);
    auto* lay = new QVBoxLayout(outCard);
    lay->setContentsMargins(10, 8, 10, 10);
    lay->setSpacing(5);
    auto* hdr = new QHBoxLayout();
    auto* title = new QLabel(titleText, outCard);
    title->setObjectName(QStringLiteral("CardTitle"));
    auto* closeBtn = new QPushButton(QStringLiteral("\u00D7"), outCard);
    closeBtn->setFixedSize(22, 22);
    QObject::connect(closeBtn, &QPushButton::clicked, outCard, onClose);
    hdr->addWidget(title, 1);
    hdr->addWidget(closeBtn);
    lay->addLayout(hdr);
    return lay;
}

QDoubleSpinBox* makeSpinBox(QWidget* parent, double minV, double maxV, double val, int dec, const QString& suf)
{
    auto* sp = new QDoubleSpinBox(parent);
    sp->setButtonSymbols(QAbstractSpinBox::NoButtons);
    sp->setRange(minV, maxV);
    sp->setDecimals(dec);
    sp->setValue(val);
    sp->setSuffix(suf);
    return sp;
}

} // namespace

SurfaceWorkflowCards::SurfaceWorkflowCards(QWidget* viewportHost, QObject* parent)
    : QObject(parent), m_host(viewportHost) {}

void SurfaceWorkflowCards::styleCard(QFrame* card)
{
    if (!card) return;
    if (m_darkSky) {
        card->setStyleSheet(QStringLiteral(
            "QFrame#SurfaceWorkflowCard { background: #1E242E; border: 1px solid #3B4657; border-radius: 9px; }"
            "QLabel { color: #E2E8F0; font-size: 8.1pt; background: transparent; }"
            "QLabel#CardTitle { color: #5EEAD4; font-weight: 700; font-size: 9.2pt; }"
            "QLabel#SubCaption { color: #94A3B8; font-size: 7.5pt; }"
            "QLabel#CardMetric { background: #134E4A; color: #99F6E4; border: 1px solid #14B8A6; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 600; }"
            "QLabel#WarnMetric { background: #450A0A; color: #FCA5A5; border: 1px solid #EF4444; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 700; }"
            "QLabel#ChipBox { background: #11161D; color: #FDBA74; border: 1px solid #9A3412; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 600; }"
            "QDoubleSpinBox, QComboBox { background: #11161D; color: #F8FAFC; border: 1px solid #475569; border-radius: 4px; padding: 2px 5px; }"
            "QComboBox::drop-down { border: none; width: 18px; background: transparent; }"
            "QComboBox::down-arrow { image: url(:/icons/fusion/chevron_down_dark.png); width: 10px; height: 10px; border: none; }"
            "QComboBox QAbstractItemView { background: #11161D; color: #F8FAFC; border: 1px solid #475569; selection-background-color: #0284C7; }"
            "QCheckBox { color: #CBD5E1; font-size: 8pt; background: transparent; }"
            "QPushButton { background: #27303E; color: #E2E8F0; border: 1px solid #475569; border-radius: 5px; padding: 4px 8px; font-size: 8pt; font-weight: 600; }"
            "QPushButton:checked { background: #0284C7; color: #FFFFFF; border-color: #38BDF8; }"
            "QPushButton#PrimaryBtn { background: #0D9488; color: #FFFFFF; border-color: #14B8A6; font-weight: 700; }"
            "QPushButton#DangerBtn { background: #7F1D1D; color: #FECACA; border-color: #EF4444; }"));
    } else {
        card->setStyleSheet(QStringLiteral(
            "QFrame#SurfaceWorkflowCard { background: #FFFFFF; border: 1px solid #CBD5E1; border-radius: 9px; }"
            "QLabel { color: #1E293B; font-size: 8.1pt; background: transparent; }"
            "QLabel#CardTitle { color: #0F766E; font-weight: 700; font-size: 9.2pt; }"
            "QLabel#SubCaption { color: #64748B; font-size: 7.5pt; }"
            "QLabel#CardMetric { background: #F0FDFA; color: #0F766E; border: 1px solid #5EEAD4; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 600; }"
            "QLabel#WarnMetric { background: #FEE2E2; color: #B91C1C; border: 1px solid #FCA5A5; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 700; }"
            "QLabel#ChipBox { background: #FFF7ED; color: #9A3412; border: 1px solid #FDBA74; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 600; }"
            "QDoubleSpinBox, QComboBox { background: #FFFFFF; color: #0F172A; border: 1px solid #CBD5E1; border-radius: 4px; padding: 2px 5px; }"
            "QComboBox::drop-down { border: none; width: 18px; background: transparent; }"
            "QComboBox::down-arrow { image: url(:/icons/fusion/chevron_down_light.png); width: 10px; height: 10px; border: none; }"
            "QComboBox QAbstractItemView { background: #FFFFFF; color: #0F172A; border: 1px solid #CBD5E1; selection-background-color: #DBEAFE; selection-color: #0F172A; }"
            "QCheckBox { color: #334155; font-size: 8pt; background: transparent; }"
            "QPushButton { background: #F1F5F9; color: #1E293B; border: 1px solid #CBD5E1; border-radius: 5px; padding: 4px 8px; font-size: 8pt; font-weight: 600; }"
            "QPushButton:checked { background: #0284C7; color: #FFFFFF; border-color: #0369A1; }"
            "QPushButton#PrimaryBtn { background: #0D9488; color: #FFFFFF; border-color: #0F766E; font-weight: 700; }"
            "QPushButton#DangerBtn { background: #FEE2E2; color: #B91C1C; border-color: #FCA5A5; }"));
    }
}

void SurfaceWorkflowCards::ensureKeepOutCard()
{
    if (m_keepOutCard || !m_host) return;
    auto* lay = createCardShell(m_host, 286, QStringLiteral("Keep-Out & 4 Wheel Arch (Q4)"),
                                m_keepOutCard, [this]() { hideAllCards(); emit cardClosed(); });

    m_koChipsLabel = new QLabel(QStringLiteral("Active Obstacles: 4 Wheel Arch"), m_keepOutCard);
    m_koChipsLabel->setObjectName(QStringLiteral("ChipBox"));
    m_koChipsLabel->setWordWrap(true);
    lay->addWidget(m_koChipsLabel);

    auto* clrRow = new QHBoxLayout();
    clrRow->addWidget(new QLabel(QStringLiteral("Min Clearance (c_min):"), m_keepOutCard));
    m_koMinClrSpin = makeSpinBox(m_keepOutCard, 0.5, 100.0, 10.0, 1, QStringLiteral(" mm"));
    clrRow->addWidget(m_koMinClrSpin, 1);
    lay->addLayout(clrRow);

    m_koThickChk = new QCheckBox(QStringLiteral("Include Wall Thickness (t = 2.5 mm)"), m_keepOutCard);
    m_koThickChk->setChecked(true);
    lay->addWidget(m_koThickChk);

    m_koGlowChk = new QCheckBox(QStringLiteral("Live Clearance Glow [K] (< 5 ms BVH)"), m_keepOutCard);
    m_koGlowChk->setChecked(true);
    connect(m_koGlowChk, &QCheckBox::toggled, this, &SurfaceWorkflowCards::keepOutGlowToggled);
    lay->addWidget(m_koGlowChk);

    auto* waLbl = new QLabel(QStringLiteral("4 Wheel Arch Envelopes (Q4 Wave 1):"), m_keepOutCard);
    waLbl->setObjectName(QStringLiteral("SubCaption"));
    lay->addWidget(waLbl);

    auto* grid = new QGridLayout();
    grid->setSpacing(4);
    m_waOdSpin = makeSpinBox(m_keepOutCard, 200.0, 1400.0, 680.0, 1, QStringLiteral(" mm"));
    m_waWidthSpin = makeSpinBox(m_keepOutCard, 60.0, 500.0, 245.0, 1, QStringLiteral(" mm"));
    m_waBumpSpin = makeSpinBox(m_keepOutCard, 0.0, 350.0, 90.0, 1, QStringLiteral(" mm"));
    m_waReboundSpin = makeSpinBox(m_keepOutCard, 0.0, 350.0, 70.0, 1, QStringLiteral(" mm"));
    m_waFrontSteerSpin = makeSpinBox(m_keepOutCard, 0.0, 55.0, 35.0, 1, QStringLiteral(" deg"));
    m_waRearSteerSpin = makeSpinBox(m_keepOutCard, 0.0, 55.0, 0.0, 1, QStringLiteral(" deg"));
    grid->addWidget(new QLabel(QStringLiteral("OD:"), m_keepOutCard), 0, 0);      grid->addWidget(m_waOdSpin, 0, 1);
    grid->addWidget(new QLabel(QStringLiteral("W:"), m_keepOutCard), 0, 2);       grid->addWidget(m_waWidthSpin, 0, 3);
    grid->addWidget(new QLabel(QStringLiteral("Bump:"), m_keepOutCard), 1, 0);    grid->addWidget(m_waBumpSpin, 1, 1);
    grid->addWidget(new QLabel(QStringLiteral("Reb:"), m_keepOutCard), 1, 2);     grid->addWidget(m_waReboundSpin, 1, 3);
    grid->addWidget(new QLabel(QStringLiteral("F.Str:"), m_keepOutCard), 2, 0);   grid->addWidget(m_waFrontSteerSpin, 2, 1);
    grid->addWidget(new QLabel(QStringLiteral("R.Str:"), m_keepOutCard), 2, 2);   grid->addWidget(m_waRearSteerSpin, 2, 3);
    lay->addLayout(grid);

    m_koStatusLabel = new QLabel(QStringLiteral("Unified Keep-Out BVH ready"), m_keepOutCard);
    m_koStatusLabel->setObjectName(QStringLiteral("CardMetric"));
    m_koStatusLabel->setWordWrap(true);
    lay->addWidget(m_koStatusLabel);

    auto* btnRow = new QHBoxLayout();
    auto* genBtn = new QPushButton(QStringLiteral("Generate 4 Arches"), m_keepOutCard);
    genBtn->setObjectName(QStringLiteral("GenerateWheelArchesBtn"));
    auto* pushBtn = new QPushButton(QStringLiteral("Auto Push-Out"), m_keepOutCard);
    pushBtn->setObjectName(QStringLiteral("PrimaryBtn"));
    connect(genBtn, &QPushButton::clicked, this, [this]() {
        emit keepOutGenerateWheelArchesRequested(readWheelParamsFromUi(), m_koMinClrSpin->value(), m_koThickChk->isChecked());
    });
    connect(pushBtn, &QPushButton::clicked, this, [this]() {
        emit keepOutAutoPushOutRequested(m_koMinClrSpin->value(), m_koThickChk->isChecked());
    });
    btnRow->addWidget(genBtn);
    btnRow->addWidget(pushBtn, 1);
    lay->addLayout(btnRow);

    styleCard(m_keepOutCard);
    m_keepOutCard->hide();
}

void SurfaceWorkflowCards::ensureShrinkWrapCard()
{
    if (m_shrinkWrapCard || !m_host) return;
    auto* lay = createCardShell(m_host, 282, QStringLiteral("Shrink Wrap (L0 / L1 / L2 LOD)"),
                                m_shrinkWrapCard, [this]() { hideAllCards(); emit cardClosed(); });

    auto* lvlRow = new QHBoxLayout();
    m_swL0Btn = new QPushButton(QStringLiteral("L0 Fast"), m_shrinkWrapCard);
    m_swL0Btn->setCheckable(true);
    m_swL0Btn->setChecked(true);
    m_swL1Btn = new QPushButton(QStringLiteral("L1 Detail"), m_shrinkWrapCard);
    m_swL1Btn->setCheckable(true);
    m_swL2Btn = new QPushButton(QStringLiteral("L2 LOD"), m_shrinkWrapCard);
    m_swL2Btn->setObjectName(QStringLiteral("ShrinkWrapL2Btn"));
    m_swL2Btn->setToolTip(QStringLiteral("Multi-Res Local-Frame Darboux LOD (L2, <= 8,000 quads)"));
    m_swL2Btn->setCheckable(true);
    connect(m_swL0Btn, &QPushButton::toggled, this, [this](bool on) { if (on || m_swLevel == 0) setShrinkWrapLevel(0); });
    connect(m_swL1Btn, &QPushButton::toggled, this, [this](bool on) { if (on || m_swLevel == 1) setShrinkWrapLevel(1); });
    connect(m_swL2Btn, &QPushButton::toggled, this, [this](bool on) { if (on || m_swLevel == 2) setShrinkWrapLevel(2); });
    lvlRow->addWidget(m_swL0Btn, 1);
    lvlRow->addWidget(m_swL1Btn, 1);
    lvlRow->addWidget(m_swL2Btn, 1);
    lay->addLayout(lvlRow);

    auto* slHdr = new QHBoxLayout();
    slHdr->addWidget(new QLabel(QStringLiteral("Smooth \u2194 Fit:"), m_shrinkWrapCard));
    m_swSmoothValueLbl = new QLabel(QStringLiteral("0.50 (Balanced)"), m_shrinkWrapCard);
    slHdr->addWidget(m_swSmoothValueLbl);
    lay->addLayout(slHdr);

    m_swSmoothSlider = new QSlider(Qt::Horizontal, m_shrinkWrapCard);
    m_swSmoothSlider->setRange(0, 100);
    m_swSmoothSlider->setValue(50);
    connect(m_swSmoothSlider, &QSlider::valueChanged, this, [this](int val) {
        const double r = val / 100.0;
        const QString tag = (r < 0.35) ? QStringLiteral("Smooth") : (r > 0.70 ? QStringLiteral("Tight Fit") : QStringLiteral("Balanced"));
        if (m_swSmoothValueLbl) m_swSmoothValueLbl->setText(QStringLiteral("%1 (%2)").arg(r, 0, 'f', 2).arg(tag));
    });
    lay->addWidget(m_swSmoothSlider);

    auto* dRow = new QHBoxLayout();
    dRow->addWidget(new QLabel(QStringLiteral("Max Search Dist:"), m_shrinkWrapCard));
    m_swSearchDistSpin = makeSpinBox(m_shrinkWrapCard, 2.0, 100.0, 15.0, 1, QStringLiteral(" mm"));
    dRow->addWidget(m_swSearchDistSpin, 1);
    lay->addLayout(dRow);

    m_swPinChk = new QCheckBox(QStringLiteral("Respect Pin (\u03C9=2) / Free-Pull (\u03C9=0)"), m_shrinkWrapCard);
    m_swPinChk->setChecked(true);
    m_swHolesChk = new QCheckBox(QStringLiteral("Exclude Kept Scan Holes (1.5 mm)"), m_shrinkWrapCard);
    m_swHolesChk->setChecked(true);
    m_swSymChk = new QCheckBox(QStringLiteral("Respect Live Symmetry G1 Plane"), m_shrinkWrapCard);
    m_swSymChk->setChecked(true);
    lay->addWidget(m_swPinChk);
    lay->addWidget(m_swHolesChk);
    lay->addWidget(m_swSymChk);

    m_swMetricLbl = new QLabel(QStringLiteral("Ready · Heatmap [H] shows signed deviation"), m_shrinkWrapCard);
    m_swMetricLbl->setObjectName(QStringLiteral("CardMetric"));
    m_swMetricLbl->setWordWrap(true);
    lay->addWidget(m_swMetricLbl);

    auto* btnRow = new QHBoxLayout();
    auto* runBtn = new QPushButton(QStringLiteral("Run Shrink Wrap"), m_shrinkWrapCard);
    runBtn->setObjectName(QStringLiteral("PrimaryBtn"));
    m_swClearBtn = new QPushButton(QStringLiteral("Clear to L0"), m_shrinkWrapCard);
    connect(runBtn, &QPushButton::clicked, this, [this]() {
        if (m_swLevel == 2) {
            emit shrinkWrapL2LodRequested(m_swSmoothSlider->value() / 100.0, m_swSearchDistSpin->value(),
                                          m_swPinChk->isChecked(), m_swSymChk->isChecked());
        } else {
            emit shrinkWrapRunRequested(m_swLevel == 1, m_swSmoothSlider->value() / 100.0, m_swSearchDistSpin->value(),
                                        m_swPinChk->isChecked(), m_swHolesChk->isChecked(), m_swSymChk->isChecked());
        }
    });
    connect(m_swClearBtn, &QPushButton::clicked, this, &SurfaceWorkflowCards::shrinkWrapClearToL0Requested);
    btnRow->addWidget(runBtn, 1);
    btnRow->addWidget(m_swClearBtn);
    lay->addLayout(btnRow);

    styleCard(m_shrinkWrapCard);
    m_shrinkWrapCard->hide();
}

void SurfaceWorkflowCards::ensureTrimCard()
{
    if (m_trimCard || !m_host) return;
    auto* lay = createCardShell(m_host, 274, QStringLiteral("Overbuild & Trim (P5)"),
                                m_trimCard, [this]() { hideAllCards(); emit cardClosed(); });

    m_trimProjCombo = new QComboBox(m_trimCard);
    m_trimProjCombo->addItems({QStringLiteral("Forward (+Sketch Normal)"),
                               QStringLiteral("Bidirectional (\u00B1Normal)"),
                               QStringLiteral("Custom Direction")});
    m_trimProjCombo->setCurrentIndex(1);
    lay->addWidget(m_trimProjCombo);

    m_trimActionCombo = new QComboBox(m_trimCard);
    m_trimActionCombo->addItems({QStringLiteral("Keep Selected Region"), QStringLiteral("Remove Selected Region")});
    lay->addWidget(m_trimActionCombo);

    m_trimInfoLbl = new QLabel(QStringLiteral("Analytic Curves: 2.1x speed · -2.8x STEP size"), m_trimCard);
    m_trimInfoLbl->setObjectName(QStringLiteral("CardMetric"));
    m_trimInfoLbl->setWordWrap(true);
    lay->addWidget(m_trimInfoLbl);

    m_trimProgressBar = new QProgressBar(m_trimCard);
    m_trimProgressBar->setRange(0, 100);
    m_trimProgressBar->setFixedHeight(8);
    m_trimProgressBar->setTextVisible(false);
    m_trimProgressBar->hide();
    lay->addWidget(m_trimProgressBar);

    auto* btnRow = new QHBoxLayout();
    auto* applyBtn = new QPushButton(QStringLiteral("Apply Overbuild Trim"), m_trimCard);
    applyBtn->setObjectName(QStringLiteral("PrimaryBtn"));
    m_trimCancelBtn = new QPushButton(QStringLiteral("Cancel Worker"), m_trimCard);
    m_trimCancelBtn->setObjectName(QStringLiteral("DangerBtn"));
    m_trimCancelBtn->hide();
    connect(applyBtn, &QPushButton::clicked, this, [this]() {
        emit overbuildTrimApplyRequested(m_trimProjCombo->currentIndex(), m_trimActionCombo->currentIndex());
    });
    connect(m_trimCancelBtn, &QPushButton::clicked, this, &SurfaceWorkflowCards::overbuildTrimCancelWorkerRequested);
    btnRow->addWidget(applyBtn, 1);
    btnRow->addWidget(m_trimCancelBtn);
    lay->addLayout(btnRow);

    styleCard(m_trimCard);
    m_trimCard->hide();
}

void SurfaceWorkflowCards::ensureBossCard()
{
    if (m_bossCard || !m_host) return;
    auto* lay = createCardShell(m_host, 284, QStringLiteral("Hero #17 \u00B7 Up-to-Fairing Boss"),
                                m_bossCard, [this]() { hideAllCards(); emit cardClosed(); });

    m_bossThicknessLbl = new QLabel(QStringLiteral("Auto t_local = 2.50 mm (Max Safe Embed <= 0.40 mm)"), m_bossCard);
    m_bossThicknessLbl->setObjectName(QStringLiteral("SubCaption"));
    m_bossThicknessLbl->setWordWrap(true);
    lay->addWidget(m_bossThicknessLbl);

    auto* eRow = new QHBoxLayout();
    eRow->addWidget(new QLabel(QStringLiteral("Inner Skin Embed:"), m_bossCard));
    m_bossEmbedSpin = makeSpinBox(m_bossCard, 0.05, 2.00, 0.40, 2, QStringLiteral(" mm"));
    m_bossEmbedSpin->setObjectName(QStringLiteral("FairingBossEmbedSpin"));
    m_bossEmbedSpin->setSingleStep(0.05);
    connect(m_bossEmbedSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double val) {
        const double maxSafe = std::min(0.40, 0.40 * m_bossTLocalMm);
        const bool ok = val > 0.0 && val <= maxSafe + 1e-6;
        updateFairingBossStatus(ok, ok
            ? QStringLiteral("\u2713 OuterSkin Safe (0% Touched · embed +%1 mm)").arg(val, 0, 'f', 2)
            : QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN: embed %1 > max %2 mm").arg(val, 0, 'f', 2).arg(maxSafe, 0, 'f', 2));
    });
    eRow->addWidget(m_bossEmbedSpin, 1);
    lay->addLayout(eRow);

    auto* dRow = new QHBoxLayout();
    dRow->addWidget(new QLabel(QStringLiteral("Boss Draft Angle:"), m_bossCard));
    m_bossDraftSpin = makeSpinBox(m_bossCard, 0.0, 10.0, 1.5, 1, QStringLiteral(" deg"));
    m_bossDraftSpin->setSingleStep(0.5);
    dRow->addWidget(m_bossDraftSpin, 1);
    lay->addLayout(dRow);

    m_bossSafeBadge = new QLabel(QStringLiteral("\u2713 OuterSkin Safe (0% Touched)"), m_bossCard);
    m_bossSafeBadge->setObjectName(QStringLiteral("CardMetric"));
    m_bossSafeBadge->setWordWrap(true);
    lay->addWidget(m_bossSafeBadge);

    auto* applyBtn = new QPushButton(QStringLiteral("Apply Fairing Boss (Fuse)"), m_bossCard);
    applyBtn->setObjectName(QStringLiteral("PrimaryBtn"));
    connect(applyBtn, &QPushButton::clicked, this, [this]() {
        emit fairingBossApplyRequested(m_bossEmbedSpin->value(), m_bossDraftSpin->value());
    });
    lay->addWidget(applyBtn);

    styleCard(m_bossCard);
    m_bossCard->hide();
}

SubDCore::WheelArchParams SurfaceWorkflowCards::readWheelParamsFromUi() const
{
    SubDCore::WheelArchParams p;
    if (m_waOdSpin) p.tireOdMm = m_waOdSpin->value();
    if (m_waWidthSpin) p.tireWidthMm = m_waWidthSpin->value();
    if (m_waBumpSpin) p.bumpMm = m_waBumpSpin->value();
    if (m_waReboundSpin) p.reboundMm = m_waReboundSpin->value();
    if (m_waFrontSteerSpin) p.frontSteerDeg = m_waFrontSteerSpin->value();
    if (m_waRearSteerSpin) p.rearSteerDeg = m_waRearSteerSpin->value();
    return p;
}

void SurfaceWorkflowCards::showKeepOutCard(
    const QStringList& activeKeepOutIds, double minClearanceMm, int violatingVerts, double actualMinClrMm,
    bool glowActive, const SubDCore::WheelArchParams& wheelParams, bool wheelArchOn)
{
    hideAllCards();
    ensureKeepOutCard();
    if (!m_keepOutCard) return;
    {
        const QSignalBlocker b1(m_koMinClrSpin), b2(m_koGlowChk);
        m_koMinClrSpin->setValue(std::clamp(minClearanceMm, 0.5, 100.0));
        m_koGlowChk->setChecked(glowActive);
        m_waOdSpin->setValue(wheelParams.tireOdMm);
        m_waWidthSpin->setValue(wheelParams.tireWidthMm);
        m_waBumpSpin->setValue(wheelParams.bumpMm);
        m_waReboundSpin->setValue(wheelParams.reboundMm);
        m_waFrontSteerSpin->setValue(wheelParams.frontSteerDeg);
        m_waRearSteerSpin->setValue(wheelParams.rearSteerDeg);
    }
    QStringList chips = activeKeepOutIds;
    if (wheelArchOn) chips.push_back(QStringLiteral("4 Wheel Arch (Q4)"));
    updateKeepOutStatus(chips, actualMinClrMm, violatingVerts);
    repositionInHost();
    m_keepOutCard->show();
    m_keepOutCard->raise();
}

void SurfaceWorkflowCards::updateKeepOutStatus(
    const QStringList& activeKeepOutIds, double actualMinClrMm, int violatingVerts, const QString& warningMsg)
{
    if (!m_keepOutCard) return;
    if (m_koChipsLabel) {
        m_koChipsLabel->setText(activeKeepOutIds.isEmpty()
            ? QStringLiteral("Obstacles: Click Sidebar Keep-Out Shield or Generate 4 Arches")
            : QStringLiteral("Obstacles: %1").arg(activeKeepOutIds.join(QStringLiteral(" · "))));
    }
    if (m_koStatusLabel) {
        const bool warn = (violatingVerts > 0) || !warningMsg.isEmpty();
        m_koStatusLabel->setObjectName(warn ? QStringLiteral("WarnMetric") : QStringLiteral("CardMetric"));
        m_koStatusLabel->setText(!warningMsg.isEmpty() ? warningMsg : (violatingVerts > 0
            ? QStringLiteral("WARN_KEEPOUT_CLEARANCE: MinClr = %1 mm (%2 verts)").arg(actualMinClrMm, 0, 'f', 1).arg(violatingVerts)
            : QStringLiteral("\u2713 Keep-Out Clear: MinClr +%1 mm (0 clashes)").arg(actualMinClrMm, 0, 'f', 1)));
        styleCard(m_keepOutCard);
    }
}

void SurfaceWorkflowCards::setKeepOutGlowChecked(bool enabled)
{
    if (!m_koGlowChk) return;
    const QSignalBlocker blk(m_koGlowChk);
    m_koGlowChk->setChecked(enabled);
}

void SurfaceWorkflowCards::showShrinkWrapCard(bool isL1, double smoothFitRatio, double rmsMm, double p95Mm, double maxMm, bool hasPreL0)
{
    hideAllCards();
    ensureShrinkWrapCard();
    if (!m_shrinkWrapCard) return;
    setShrinkWrapLevel(isL1 ? 1 : 0);
    m_swSmoothSlider->setValue(std::clamp(static_cast<int>(std::llround(smoothFitRatio * 100.0)), 0, 100));
    if (m_swClearBtn) m_swClearBtn->setEnabled(hasPreL0);
    if (rmsMm > 0.0) updateShrinkWrapMetrics(rmsMm, p95Mm, maxMm, QString());
    repositionInHost();
    m_shrinkWrapCard->show();
    m_shrinkWrapCard->raise();
}

void SurfaceWorkflowCards::setShrinkWrapLevel(int level)
{
    m_swLevel = std::clamp(level, 0, 2);
    const QSignalBlocker b0(m_swL0Btn), b1(m_swL1Btn), b2(m_swL2Btn);
    if (m_swL0Btn) m_swL0Btn->setChecked(m_swLevel == 0);
    if (m_swL1Btn) m_swL1Btn->setChecked(m_swLevel == 1);
    if (m_swL2Btn) m_swL2Btn->setChecked(m_swLevel == 2);
}

void SurfaceWorkflowCards::updateShrinkWrapMetrics(double rmsMm, double p95Mm, double maxMm, const QString& summary)
{
    if (!m_swMetricLbl) return;
    m_swMetricLbl->setText(!summary.isEmpty() ? summary
        : QStringLiteral("\u2713 Interior RMS %1 mm · P95 %2 mm · Max %3 mm").arg(rmsMm, 0, 'f', 3).arg(p95Mm, 0, 'f', 3).arg(maxMm, 0, 'f', 2));
}

void SurfaceWorkflowCards::setShrinkWrapClearEnabled(bool enabled)
{
    if (m_swClearBtn) m_swClearBtn->setEnabled(enabled);
}

void SurfaceWorkflowCards::showOverbuildTrimCard(int targetFaceCount, bool isSolid)
{
    hideAllCards();
    ensureTrimCard();
    if (!m_trimCard) return;
    if (m_trimInfoLbl) {
        const bool willAsync = isSolid ? (targetFaceCount > 50) : (targetFaceCount > 200);
        m_trimInfoLbl->setText(QStringLiteral("Target: %1 (%2f) · %3")
            .arg(isSolid ? QStringLiteral("Solid") : QStringLiteral("SurfaceShell"))
            .arg(targetFaceCount)
            .arg(willAsync ? QStringLiteral("Tier-4 Background Worker") : QStringLiteral("Fast Inline Analytic")));
    }
    repositionInHost();
    m_trimCard->show();
    m_trimCard->raise();
}

void SurfaceWorkflowCards::setTrimWorkerProgress(bool active, const QString& text, int pct)
{
    if (!m_trimCard) return;
    if (m_trimProgressBar) { m_trimProgressBar->setVisible(active); m_trimProgressBar->setValue(std::clamp(pct, 0, 100)); }
    if (m_trimCancelBtn) m_trimCancelBtn->setVisible(active);
    if (m_trimInfoLbl && !text.isEmpty()) m_trimInfoLbl->setText(text);
}

void SurfaceWorkflowCards::showFairingBossCard(double tLocalMm, double embedMm, double draftDeg,
                                               bool outerSafe, const QString& diagnosticMsg)
{
    hideAllCards();
    ensureBossCard();
    if (!m_bossCard) return;
    m_bossTLocalMm = std::max(0.20, tLocalMm);
    const double maxSafe = std::min(0.40, 0.40 * m_bossTLocalMm);
    if (m_bossThicknessLbl) {
        m_bossThicknessLbl->setText(QStringLiteral("Auto t_local = %1 mm (Max Safe Embed <= %2 mm)")
                                        .arg(m_bossTLocalMm, 0, 'f', 2).arg(maxSafe, 0, 'f', 2));
    }
    {
        const QSignalBlocker b1(m_bossEmbedSpin), b2(m_bossDraftSpin);
        m_bossEmbedSpin->setValue(embedMm);
        m_bossDraftSpin->setValue(draftDeg);
    }
    updateFairingBossStatus(outerSafe, diagnosticMsg.isEmpty()
        ? QStringLiteral("\u2713 OuterSkin Safe (0% Touched · embed +%1 mm)").arg(embedMm, 0, 'f', 2)
        : diagnosticMsg);
    repositionInHost();
    m_bossCard->show();
    m_bossCard->raise();
}

void SurfaceWorkflowCards::updateFairingBossStatus(bool outerSafe, const QString& msg)
{
    if (!m_bossSafeBadge) return;
    m_bossSafeBadge->setText(msg);
    styleBossBadge(outerSafe);
}

void SurfaceWorkflowCards::styleBossBadge(bool safe)
{
    if (!m_bossSafeBadge || !m_bossCard) return;
    m_bossSafeBadge->setObjectName(safe ? QStringLiteral("CardMetric") : QStringLiteral("WarnMetric"));
    styleCard(m_bossCard);
}

void SurfaceWorkflowCards::hideAllCards()
{
    for (QFrame* c : {m_keepOutCard.data(), m_shrinkWrapCard.data(), m_trimCard.data(), m_bossCard.data()}) {
        if (c) c->hide();
    }
}

bool SurfaceWorkflowCards::hasVisibleCard() const noexcept
{
    return (m_keepOutCard && m_keepOutCard->isVisible()) || (m_shrinkWrapCard && m_shrinkWrapCard->isVisible()) ||
           (m_trimCard && m_trimCard->isVisible()) || (m_bossCard && m_bossCard->isVisible());
}

void SurfaceWorkflowCards::repositionInHost()
{
    if (!m_host) return;
    const int maxH = std::max(240, m_host->height() - 156);
    const QPoint topLeft(12, 52);
    for (QFrame* c : {m_keepOutCard.data(), m_shrinkWrapCard.data(), m_trimCard.data(), m_bossCard.data()}) {
        if (!c) continue;
        c->setMaximumHeight(maxH);
        c->adjustSize();
        c->move(topLeft);
    }
}

void SurfaceWorkflowCards::applyTheme(bool darkSky)
{
    m_darkSky = darkSky;
    for (QFrame* c : {m_keepOutCard.data(), m_shrinkWrapCard.data(), m_trimCard.data(), m_bossCard.data()}) {
        styleCard(c);
    }
}

} // namespace TubeCAD::AppShell
