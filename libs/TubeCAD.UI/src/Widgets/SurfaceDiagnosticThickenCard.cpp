// libs/TubeCAD.UI/src/Widgets/SurfaceDiagnosticThickenCard.cpp
// INS-SF-04/F01 Diagnostic Thicken Shell card + Wave 2 collapsible Power Shell 5.0 (SF-31).
// Uses internal QScrollArea clamped to height - 156 so expanded Power Shell + Clamped List keeps 0 px^2 overlap on *Iso.
#include <TubeCAD/UI/Widgets/SurfacePanelSplitCard.h>

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>

namespace TubeCAD::UI {

SurfaceDiagnosticThickenCard::SurfaceDiagnosticThickenCard(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("SurfaceDiagnosticThickenCard"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFrameShape(QFrame::NoFrame);
    setFixedWidth(306);
    hide();

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(10, 7, 10, 8);
    outer->setSpacing(4);

    auto* hdr = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("Diagnostic Thicken Shell"), this);
    title->setObjectName(QStringLiteral("CardTitle"));
    auto* closeBtn = new QPushButton(QStringLiteral("\u00D7"), this);
    closeBtn->setFixedSize(22, 22);
    connect(closeBtn, &QPushButton::clicked, this, &SurfaceDiagnosticThickenCard::closeRequested);
    hdr->addWidget(title, 1);
    hdr->addWidget(closeBtn);
    outer->addLayout(hdr);

    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setObjectName(QStringLiteral("ThickenScrollArea"));
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setAttribute(Qt::WA_NoSystemBackground, true);
    if (QWidget* vp = m_scrollArea->viewport()) {
        vp->setAutoFillBackground(false);
        vp->setAttribute(Qt::WA_StyledBackground, true);
    }

    m_scrollBody = new QWidget(m_scrollArea);
    m_scrollBody->setObjectName(QStringLiteral("ThickenScrollBody"));
    m_scrollBody->setAttribute(Qt::WA_StyledBackground, true);
    auto* root = new QVBoxLayout(m_scrollBody);
    root->setContentsMargins(3, 2, 7, 2);
    root->setSpacing(4);

    auto* tRow = new QHBoxLayout();
    tRow->addWidget(new QLabel(QStringLiteral("Wall Thickness (t):"), m_scrollBody));
    m_thicknessSpin = new QDoubleSpinBox(m_scrollBody);
    m_thicknessSpin->setObjectName(QStringLiteral("ThickenWallSpin"));
    m_thicknessSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_thicknessSpin->setRange(0.40, 25.00);
    m_thicknessSpin->setSingleStep(0.25);
    m_thicknessSpin->setDecimals(2);
    m_thicknessSpin->setValue(2.50);
    m_thicknessSpin->setSuffix(QStringLiteral(" mm"));
    tRow->addWidget(m_thicknessSpin, 1);
    root->addLayout(tRow);

    auto* dirRow = new QHBoxLayout();
    m_inwardBtn = new QPushButton(QStringLiteral("Inward (A-Skin)"), m_scrollBody);
    m_inwardBtn->setCheckable(true);
    m_outwardBtn = new QPushButton(QStringLiteral("Outward"), m_scrollBody);
    m_outwardBtn->setCheckable(true);
    connect(m_inwardBtn, &QPushButton::toggled, this, [this](bool on) { if (on || m_inward) { m_inward = true; updateDirectionButtons(); } });
    connect(m_outwardBtn, &QPushButton::toggled, this, [this](bool on) { if (on || !m_inward) { m_inward = false; updateDirectionButtons(); } });
    dirRow->addWidget(m_inwardBtn, 1);
    dirRow->addWidget(m_outwardBtn, 1);
    root->addLayout(dirRow);

    auto* rimLbl = new QLabel(QStringLiteral("Rim Profile (Soft Bevel 2.5 default for scans):"), m_scrollBody);
    rimLbl->setObjectName(QStringLiteral("SubCaption"));
    root->addWidget(rimLbl);

    auto* rimRow = new QHBoxLayout();
    m_rimSoftBtn = new QPushButton(QStringLiteral("Soft Bevel 2.5"), m_scrollBody);
    m_rimSoftBtn->setCheckable(true);
    m_rimRoundBtn = new QPushButton(QStringLiteral("Rounded"), m_scrollBody);
    m_rimRoundBtn->setCheckable(true);
    m_rimFlatBtn = new QPushButton(QStringLiteral("Flat"), m_scrollBody);
    m_rimFlatBtn->setCheckable(true);
    connect(m_rimSoftBtn, &QPushButton::toggled, this, [this](bool on) { if (on || m_rimProfile == 0) { m_rimProfile = 0; updateRimButtons(); } });
    connect(m_rimRoundBtn, &QPushButton::toggled, this, [this](bool on) { if (on || m_rimProfile == 1) { m_rimProfile = 1; updateRimButtons(); } });
    connect(m_rimFlatBtn, &QPushButton::toggled, this, [this](bool on) { if (on || m_rimProfile == 2) { m_rimProfile = 2; updateRimButtons(); } });
    rimRow->addWidget(m_rimSoftBtn, 1);
    rimRow->addWidget(m_rimRoundBtn);
    rimRow->addWidget(m_rimFlatBtn);
    root->addLayout(rimRow);

    auto* moldRow = new QHBoxLayout();
    moldRow->addWidget(new QLabel(QStringLiteral("Mold Clearance Offset:"), m_scrollBody));
    m_moldOffsetSpin = new QDoubleSpinBox(m_scrollBody);
    m_moldOffsetSpin->setObjectName(QStringLiteral("ThickenMoldOffsetSpin"));
    m_moldOffsetSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_moldOffsetSpin->setRange(-5.00, 5.00);
    m_moldOffsetSpin->setSingleStep(0.10);
    m_moldOffsetSpin->setDecimals(2);
    m_moldOffsetSpin->setValue(0.00);
    m_moldOffsetSpin->setSuffix(QStringLiteral(" mm"));
    moldRow->addWidget(m_moldOffsetSpin, 1);
    root->addLayout(moldRow);

    m_diagBanner = new QLabel(QStringLiteral("Thicken Safe \u00B7 0 Clamped Vertices"), m_scrollBody);
    m_diagBanner->setObjectName(QStringLiteral("ThickenDiagBanner"));
    m_diagBanner->setWordWrap(true);
    root->addWidget(m_diagBanner);

    m_clampedList = new QListWidget(m_scrollBody);
    m_clampedList->setObjectName(QStringLiteral("ClampedVertList"));
    m_clampedList->setMaximumHeight(44);
    m_clampedList->hide();
    connect(m_clampedList, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (item) emit locateWorstClampedRequested(item->data(Qt::UserRole).toInt());
    });
    root->addWidget(m_clampedList);

    m_locateWorstBtn = new QPushButton(QStringLiteral("Locate Worst Clamped Vertex"), m_scrollBody);
    m_locateWorstBtn->setObjectName(QStringLiteral("LocateWorstBtn"));
    m_locateWorstBtn->setEnabled(false);
    connect(m_locateWorstBtn, &QPushButton::clicked, this, [this]() {
        if (m_worstVertexIndex >= 0) emit locateWorstClampedRequested(m_worstVertexIndex);
    });
    root->addWidget(m_locateWorstBtn);

    m_p5HintLabel = new QLabel(QStringLiteral("P5: Soft Bevel / Rounded recommended for dense scans."), m_scrollBody);
    m_p5HintLabel->setObjectName(QStringLiteral("SubCaption"));
    m_p5HintLabel->setWordWrap(true);
    root->addWidget(m_p5HintLabel);

    // Collapsible Wave 2 Power Shell 5.0 section (Variable-t / Open Faces / Auto-Relief)
    m_psToggleBtn = new QPushButton(QStringLiteral("\u25B8 Power Shell 5.0 (Variable-t / Open Faces)"), m_scrollBody);
    m_psToggleBtn->setObjectName(QStringLiteral("PowerShellToggleBtn"));
    m_psToggleBtn->setCheckable(true);
    connect(m_psToggleBtn, &QPushButton::toggled, this, &SurfaceDiagnosticThickenCard::setPowerShellExpanded);
    root->addWidget(m_psToggleBtn);

    m_psSection = new QWidget(m_scrollBody);
    m_psSection->setObjectName(QStringLiteral("PowerShellSection"));
    auto* psLay = new QVBoxLayout(m_psSection);
    psLay->setContentsMargins(4, 3, 2, 3);
    psLay->setSpacing(4);

    m_psVarThickChk = new QCheckBox(QStringLiteral("Variable-t Region #1 (<= 0.5 mm)"), m_psSection);
    m_psVarThickChk->setObjectName(QStringLiteral("PowerShellVarThickChk"));
    m_psVarThickChk->setToolTip(QStringLiteral("Variable wall thickness on Region #1 (<= 0.5 mm/edge transition)"));
    psLay->addWidget(m_psVarThickChk);

    auto* psSecRow = new QHBoxLayout();
    psSecRow->addWidget(new QLabel(QStringLiteral("Region #1 Thickness:"), m_psSection));
    m_psSecThickSpin = new QDoubleSpinBox(m_psSection);
    m_psSecThickSpin->setObjectName(QStringLiteral("PowerShellVarThickSpin"));
    m_psSecThickSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_psSecThickSpin->setRange(0.40, 25.00);
    m_psSecThickSpin->setSingleStep(0.25);
    m_psSecThickSpin->setDecimals(2);
    m_psSecThickSpin->setValue(4.00);
    m_psSecThickSpin->setSuffix(QStringLiteral(" mm"));
    psSecRow->addWidget(m_psSecThickSpin, 1);
    psLay->addLayout(psSecRow);

    m_psPierceChk = new QCheckBox(QStringLiteral("Pierce Selected Faces (Openings)"), m_psSection);
    m_psPierceChk->setObjectName(QStringLiteral("PowerShellPierceChk"));
    psLay->addWidget(m_psPierceChk);

    m_psReliefChk = new QCheckBox(QStringLiteral("Auto-Relief Pinch (<= 0.02 mm)"), m_psSection);
    m_psReliefChk->setObjectName(QStringLiteral("PowerShellReliefChk"));
    m_psReliefChk->setToolTip(QStringLiteral("Auto-Relief Pinch Guard (keeps OuterSkin drift <= 0.02 mm)"));
    m_psReliefChk->setChecked(true);
    psLay->addWidget(m_psReliefChk);

    m_psStatusLbl = new QLabel(QStringLiteral("Power Shell 5.0 ready"), m_psSection);
    m_psStatusLbl->setObjectName(QStringLiteral("SubCaption"));
    m_psStatusLbl->setWordWrap(true);
    psLay->addWidget(m_psStatusLbl);

    auto* psBtnRow = new QHBoxLayout();
    auto* psApplyBtn = new QPushButton(QStringLiteral("Apply Power Shell"), m_psSection);
    psApplyBtn->setObjectName(QStringLiteral("ApplyPowerShellBtn"));
    auto* dimBtn = new QPushButton(QStringLiteral("Dimensions..."), m_psSection);
    dimBtn->setObjectName(QStringLiteral("OpenSubDDimensionsBtn"));
    connect(psApplyBtn, &QPushButton::clicked, this, [this]() {
        emit applyPowerShellRequested(
            thicknessMm(), m_inward, m_rimProfile, moldClearanceOffsetMm(),
            m_psVarThickChk->isChecked(), m_psSecThickSpin->value(),
            m_psPierceChk->isChecked(), m_psReliefChk->isChecked());
    });
    connect(dimBtn, &QPushButton::clicked, this, &SurfaceDiagnosticThickenCard::openSubDDimensionsRequested);
    psBtnRow->addWidget(psApplyBtn, 1);
    psBtnRow->addWidget(dimBtn);
    psLay->addLayout(psBtnRow);

    m_psSection->hide();
    root->addWidget(m_psSection);

    m_scrollArea->setWidget(m_scrollBody);
    outer->addWidget(m_scrollArea, 1);

    auto* actRow = new QHBoxLayout();
    auto* applyBtn = new QPushButton(QStringLiteral("Apply Thicken"), this);
    applyBtn->setObjectName(QStringLiteral("PrimaryBtn"));
    auto* removeBtn = new QPushButton(QStringLiteral("Remove"), this);
    connect(applyBtn, &QPushButton::clicked, this, [this]() {
        emit applyThickenRequested(thicknessMm(), m_inward, m_rimProfile, moldClearanceOffsetMm());
    });
    connect(removeBtn, &QPushButton::clicked, this, &SurfaceDiagnosticThickenCard::removeThickenRequested);
    actRow->addWidget(applyBtn, 1);
    actRow->addWidget(removeBtn);
    outer->addLayout(actRow);

    updateDirectionButtons();
    updateRimButtons();
    applyThemeStyle();
    if (QWidget* p = parentWidget(); p && p->rect().isValid()) {
        repositionInParent(p->rect());
    } else {
        syncCardHeight(QRect());
    }
    if (m_powerShellExpanded) scrollPowerShellIntoView();
}

void SurfaceDiagnosticThickenCard::scrollPowerShellIntoView()
{
    if (!m_powerShellExpanded || !m_scrollArea || !m_psSection) return;
    QTimer::singleShot(0, this, [this]() {
        if (!m_powerShellExpanded || !m_scrollArea || !m_psSection || !m_psSection->isVisible()) return;
        if (m_scrollBody && m_scrollBody->layout()) m_scrollBody->layout()->activate();
        if (QScrollBar* sb = m_scrollArea->verticalScrollBar()) {
            sb->setValue(sb->maximum());
        }
    });
}

void SurfaceDiagnosticThickenCard::setPowerShellExpanded(bool expanded)
{
    m_powerShellExpanded = expanded;
    if (m_psToggleBtn) {
        const QSignalBlocker blk(m_psToggleBtn);
        m_psToggleBtn->setChecked(expanded);
        m_psToggleBtn->setText(expanded
            ? QStringLiteral("\u25BE Power Shell 5.0 (Variable-t / Open Faces)")
            : QStringLiteral("\u25B8 Power Shell 5.0 (Variable-t / Open Faces)"));
    }
    if (m_psSection) m_psSection->setVisible(expanded);
    if (QWidget* p = parentWidget(); p && p->rect().isValid()) {
        repositionInParent(p->rect());
    } else {
        syncCardHeight(QRect());
    }
    if (expanded) scrollPowerShellIntoView();
}

void SurfaceDiagnosticThickenCard::setPowerShellSummary(const QString& text, bool isWarning)
{
    m_psWarning = isWarning;
    if (m_psStatusLbl) {
        m_psStatusLbl->setText(text);
        m_psStatusLbl->setObjectName(isWarning ? QStringLiteral("WarnCaption") : QStringLiteral("SubCaption"));
        applyThemeStyle();
    }
    if (m_powerShellExpanded) scrollPowerShellIntoView();
}

void SurfaceDiagnosticThickenCard::setPowerShellConfig(
    bool enabled, bool useVarThick, double secondaryThickMm,
    bool pierceFaces, bool enableAutoRelief, bool expandIfEnabled)
{
    if (m_psVarThickChk) { const QSignalBlocker b(m_psVarThickChk); m_psVarThickChk->setChecked(useVarThick); }
    if (m_psSecThickSpin) { const QSignalBlocker b(m_psSecThickSpin); m_psSecThickSpin->setValue(std::clamp(secondaryThickMm, 0.40, 25.00)); }
    if (m_psPierceChk) { const QSignalBlocker b(m_psPierceChk); m_psPierceChk->setChecked(pierceFaces); }
    if (m_psReliefChk) { const QSignalBlocker b(m_psReliefChk); m_psReliefChk->setChecked(enableAutoRelief); }
    if (enabled && expandIfEnabled) setPowerShellExpanded(true);
    else if (!enabled && m_powerShellExpanded) setPowerShellExpanded(false);
    setPowerShellSummary(enabled
        ? QStringLiteral("Power Shell 5.0 active (Var-t=%1 \u00B7 Pierce=%2)")
              .arg(useVarThick ? QStringLiteral("ON") : QStringLiteral("OFF"))
              .arg(pierceFaces ? QStringLiteral("ON") : QStringLiteral("OFF"))
        : QStringLiteral("Power Shell 5.0 ready"), false);
}

void SurfaceDiagnosticThickenCard::setThickenDiagnostics(const SurfaceThickenDiagView& diag)
{
    {
        const QSignalBlocker b1(m_thicknessSpin), b2(m_moldOffsetSpin);
        m_thicknessSpin->setValue(std::clamp(diag.thicknessMm, 0.40, 25.00));
        m_moldOffsetSpin->setValue(std::clamp(diag.moldClearanceOffsetMm, -5.00, 5.00));
    }
    m_inward = diag.inward;
    m_rimProfile = std::clamp(diag.rimProfile, 0, 2);
    m_warnClamped = diag.warnClamped || !diag.clampedVertexIndices.empty();
    updateDirectionButtons();
    updateRimButtons();

    m_clampedList->clear();
    m_worstVertexIndex = -1;
    double worstT = std::numeric_limits<double>::infinity();
    for (int vi : diag.clampedVertexIndices) {
        const double tLoc = (vi >= 0 && static_cast<size_t>(vi) < diag.perVertexThicknessMm.size())
            ? diag.perVertexThicknessMm[static_cast<size_t>(vi)] : diag.minThicknessMm;
        if (tLoc < worstT) { worstT = tLoc; m_worstVertexIndex = vi; }
        auto* item = new QListWidgetItem(
            QStringLiteral("Vertex #%1  \u2014  t_local = %2 mm (< 70% t)").arg(vi).arg(tLoc, 0, 'f', 2));
        item->setData(Qt::UserRole, vi);
        m_clampedList->addItem(item);
    }

    if (m_warnClamped && !diag.clampedVertexIndices.empty()) {
        m_diagBanner->setText(
            QStringLiteral("WARN_THICKEN_CLAMPED (%1 verts < 70% t)\nMin T: %2 mm \u00B7 Mean T: %3 mm")
                .arg(diag.clampedVertexIndices.size()).arg(diag.minThicknessMm, 0, 'f', 2).arg(diag.meanThicknessMm, 0, 'f', 2));
        m_clampedList->show();
        m_locateWorstBtn->setEnabled(m_worstVertexIndex >= 0);
    } else {
        m_diagBanner->setText(
            QStringLiteral("\u2713 Thicken Safe \u00B7 Min T: %1 mm \u00B7 Mean T: %2 mm \u00B7 0 Clamped")
                .arg(diag.minThicknessMm, 0, 'f', 2).arg(diag.meanThicknessMm, 0, 'f', 2));
        m_clampedList->hide();
        m_locateWorstBtn->setEnabled(false);
    }

    applyThemeStyle();
    if (QWidget* p = parentWidget(); p && p->rect().isValid()) {
        repositionInParent(p->rect());
    } else {
        syncCardHeight(QRect());
    }
    if (m_powerShellExpanded) scrollPowerShellIntoView();
}

double SurfaceDiagnosticThickenCard::thicknessMm() const { return m_thicknessSpin ? m_thicknessSpin->value() : 2.50; }
double SurfaceDiagnosticThickenCard::moldClearanceOffsetMm() const { return m_moldOffsetSpin ? m_moldOffsetSpin->value() : 0.0; }
void SurfaceDiagnosticThickenCard::setDarkTheme(bool dark) { m_darkTheme = dark; applyThemeStyle(); }

void SurfaceDiagnosticThickenCard::syncCardHeight(const QRect& parentRect)
{
    const int maxH = parentRect.isValid() ? std::max(260, parentRect.height() - 156) : 408;
    setMaximumHeight(maxH);
    if (m_scrollBody && m_scrollBody->layout()) m_scrollBody->layout()->activate();
    const int bodyH = m_scrollBody ? m_scrollBody->sizeHint().height() : 240;
    const int desiredH = bodyH + 74; // header + action bar + vertical margins
    resize(width(), std::clamp(desiredH, 240, maxH));
}

void SurfaceDiagnosticThickenCard::repositionInParent(const QRect& parentRect)
{
    if (!parentRect.isValid()) return;
    syncCardHeight(parentRect);
    move(12, 52);
    if (isVisible()) raise();
}

void SurfaceDiagnosticThickenCard::updateDirectionButtons()
{
    const QSignalBlocker b0(m_inwardBtn), b1(m_outwardBtn);
    if (m_inwardBtn) m_inwardBtn->setChecked(m_inward);
    if (m_outwardBtn) m_outwardBtn->setChecked(!m_inward);
}

void SurfaceDiagnosticThickenCard::updateRimButtons()
{
    const QSignalBlocker b0(m_rimSoftBtn), b1(m_rimRoundBtn), b2(m_rimFlatBtn);
    if (m_rimSoftBtn) m_rimSoftBtn->setChecked(m_rimProfile == 0);
    if (m_rimRoundBtn) m_rimRoundBtn->setChecked(m_rimProfile == 1);
    if (m_rimFlatBtn) m_rimFlatBtn->setChecked(m_rimProfile == 2);
}

void SurfaceDiagnosticThickenCard::applyThemeStyle()
{
    const QString bBg = m_warnClamped
        ? (m_darkTheme ? QStringLiteral("#450A0A") : QStringLiteral("#FEE2E2"))
        : (m_darkTheme ? QStringLiteral("#134E4A") : QStringLiteral("#F0FDFA"));
    const QString bFg = m_warnClamped
        ? (m_darkTheme ? QStringLiteral("#FCA5A5") : QStringLiteral("#B91C1C"))
        : (m_darkTheme ? QStringLiteral("#5EEAD4") : QStringLiteral("#0F766E"));
    const QString bBd = m_warnClamped ? QStringLiteral("#EF4444") : QStringLiteral("#14B8A6");

    if (m_darkTheme) {
        setStyleSheet(QStringLiteral(
            "#SurfaceDiagnosticThickenCard { background: #1E242E; border: 1px solid #3B4657; border-radius: 9px; }"
            "#ThickenScrollArea, #ThickenScrollArea > QWidget#qt_scrollarea_viewport, #ThickenScrollBody, #PowerShellSection { background: #1E242E; border: none; }"
            "QScrollBar:vertical { background: #11161D; width: 6px; margin: 0px; border-radius: 3px; }"
            "QScrollBar::handle:vertical { background: #475569; min-height: 20px; border-radius: 3px; }"
            "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"
            "#SurfaceDiagnosticThickenCard QLabel { color: #E2E8F0; font-size: 8.2pt; background: transparent; }"
            "#CardTitle { color: #5EEAD4; font-weight: 700; font-size: 9.2pt; }"
            "#SubCaption { color: #94A3B8; font-size: 7.5pt; }"
            "#WarnCaption { color: #FCA5A5; font-size: 7.6pt; font-weight: 600; }"
            "#ThickenDiagBanner { background: %1; color: %2; border: 1px solid %3; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 700; }"
            "QListWidget { background: #11161D; color: #FCA5A5; border: 1px solid #7F1D1D; border-radius: 4px; font-size: 7.8pt; }"
            "QListWidget::item:selected, QListWidget::item:selected:!active { background: #1D4ED8; color: #FFFFFF; }"
            "QCheckBox { color: #CBD5E1; font-size: 7.9pt; background: transparent; }"
            "QDoubleSpinBox { background: #11161D; color: #F8FAFC; border: 1px solid #475569; border-radius: 4px; padding: 2px 5px; }"
            "QPushButton { background: #27303E; color: #E2E8F0; border: 1px solid #475569; border-radius: 5px; padding: 3px 7px; font-size: 8pt; font-weight: 600; }"
            "QPushButton:checked { background: #0284C7; color: #FFFFFF; border-color: #38BDF8; }"
            "QPushButton#PowerShellToggleBtn { text-align: left; background: #17202C; color: #93C5FD; border-color: #334155; font-size: 7.8pt; }"
            "QPushButton#PrimaryBtn, QPushButton#ApplyPowerShellBtn { background: #0D9488; color: #FFFFFF; border-color: #14B8A6; }"
            "QPushButton#LocateWorstBtn { background: #DC2626; color: #FFFFFF; border-color: #F87171; }"
            "QPushButton#LocateWorstBtn:disabled { background: #27303E; color: #64748B; border-color: #334155; }")
                          .arg(bBg, bFg, bBd));
    } else {
        setStyleSheet(QStringLiteral(
            "#SurfaceDiagnosticThickenCard { background: #FFFFFF; border: 1px solid #CBD5E1; border-radius: 9px; }"
            "#ThickenScrollArea, #ThickenScrollArea > QWidget#qt_scrollarea_viewport, #ThickenScrollBody, #PowerShellSection { background: #FFFFFF; border: none; }"
            "QScrollBar:vertical { background: #F1F5F9; width: 6px; margin: 0px; border-radius: 3px; }"
            "QScrollBar::handle:vertical { background: #94A3B8; min-height: 20px; border-radius: 3px; }"
            "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"
            "#SurfaceDiagnosticThickenCard QLabel { color: #1E293B; font-size: 8.2pt; background: transparent; }"
            "#CardTitle { color: #0F766E; font-weight: 700; font-size: 9.2pt; }"
            "#SubCaption { color: #64748B; font-size: 7.5pt; }"
            "#WarnCaption { color: #B91C1C; font-size: 7.6pt; font-weight: 600; }"
            "#ThickenDiagBanner { background: %1; color: %2; border: 1px solid %3; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 700; }"
            "QListWidget { background: #FEF2F2; color: #991B1B; border: 1px solid #FCA5A5; border-radius: 4px; font-size: 7.8pt; }"
            "QListWidget::item:selected, QListWidget::item:selected:!active { background: #DBEAFE; color: #0F172A; }"
            "QCheckBox { color: #334155; font-size: 7.9pt; background: transparent; }"
            "QDoubleSpinBox { background: #FFFFFF; color: #0F172A; border: 1px solid #CBD5E1; border-radius: 4px; padding: 2px 5px; }"
            "QPushButton { background: #F1F5F9; color: #1E293B; border: 1px solid #CBD5E1; border-radius: 5px; padding: 3px 7px; font-size: 8pt; font-weight: 600; }"
            "QPushButton:checked { background: #0284C7; color: #FFFFFF; border-color: #0369A1; }"
            "QPushButton#PowerShellToggleBtn { text-align: left; background: #F8FAFC; color: #0F766E; border-color: #CBD5E1; font-size: 7.8pt; }"
            "QPushButton#PrimaryBtn, QPushButton#ApplyPowerShellBtn { background: #0D9488; color: #FFFFFF; border-color: #0F766E; }"
            "QPushButton#LocateWorstBtn { background: #DC2626; color: #FFFFFF; border-color: #B91C1C; }"
            "QPushButton#LocateWorstBtn:disabled { background: #F1F5F9; color: #94A3B8; border-color: #CBD5E1; }")
                          .arg(bBg, bFg, bBd));
    }
}

} // namespace TubeCAD::UI
