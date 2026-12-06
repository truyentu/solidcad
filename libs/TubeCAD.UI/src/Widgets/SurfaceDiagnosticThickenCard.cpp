// libs/TubeCAD.UI/src/Widgets/SurfaceDiagnosticThickenCard.cpp
// INS-SF-04/F01 Diagnostic Thicken Shell card (Soft Bevel 2.5 default / Rounded / Flat, Mold Offset, Clamped Verts & [Locate Worst])
#include <TubeCAD/UI/Widgets/SurfacePanelSplitCard.h>

#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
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
    setFixedWidth(278);
    hide();

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 7, 10, 8);
    root->setSpacing(4);

    auto* hdr = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("Diagnostic Thicken Shell"), this);
    title->setObjectName(QStringLiteral("CardTitle"));
    auto* closeBtn = new QPushButton(QStringLiteral("\u00D7"), this);
    closeBtn->setFixedSize(22, 22);
    connect(closeBtn, &QPushButton::clicked, this, &SurfaceDiagnosticThickenCard::closeRequested);
    hdr->addWidget(title, 1);
    hdr->addWidget(closeBtn);
    root->addLayout(hdr);

    auto* tRow = new QHBoxLayout();
    tRow->addWidget(new QLabel(QStringLiteral("Wall Thickness (t):"), this));
    m_thicknessSpin = new QDoubleSpinBox(this);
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
    m_inwardBtn = new QPushButton(QStringLiteral("Inward (A-Skin)"), this);
    m_inwardBtn->setCheckable(true);
    m_outwardBtn = new QPushButton(QStringLiteral("Outward"), this);
    m_outwardBtn->setCheckable(true);
    connect(m_inwardBtn, &QPushButton::clicked, this, [this]() { m_inward = true; updateDirectionButtons(); });
    connect(m_outwardBtn, &QPushButton::clicked, this, [this]() { m_inward = false; updateDirectionButtons(); });
    dirRow->addWidget(m_inwardBtn, 1);
    dirRow->addWidget(m_outwardBtn, 1);
    root->addLayout(dirRow);

    auto* rimLbl = new QLabel(QStringLiteral("Rim Profile (Soft Bevel 2.5 default for scans):"), this);
    rimLbl->setObjectName(QStringLiteral("SubCaption"));
    root->addWidget(rimLbl);

    auto* rimRow = new QHBoxLayout();
    m_rimSoftBtn = new QPushButton(QStringLiteral("Soft Bevel 2.5"), this);
    m_rimSoftBtn->setCheckable(true);
    m_rimRoundBtn = new QPushButton(QStringLiteral("Rounded"), this);
    m_rimRoundBtn->setCheckable(true);
    m_rimFlatBtn = new QPushButton(QStringLiteral("Flat"), this);
    m_rimFlatBtn->setCheckable(true);
    connect(m_rimSoftBtn, &QPushButton::clicked, this, [this]() { m_rimProfile = 0; updateRimButtons(); });
    connect(m_rimRoundBtn, &QPushButton::clicked, this, [this]() { m_rimProfile = 1; updateRimButtons(); });
    connect(m_rimFlatBtn, &QPushButton::clicked, this, [this]() { m_rimProfile = 2; updateRimButtons(); });
    rimRow->addWidget(m_rimSoftBtn, 1);
    rimRow->addWidget(m_rimRoundBtn);
    rimRow->addWidget(m_rimFlatBtn);
    root->addLayout(rimRow);

    auto* moldRow = new QHBoxLayout();
    moldRow->addWidget(new QLabel(QStringLiteral("Mold Clearance Offset:"), this));
    m_moldOffsetSpin = new QDoubleSpinBox(this);
    m_moldOffsetSpin->setObjectName(QStringLiteral("ThickenMoldOffsetSpin"));
    m_moldOffsetSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_moldOffsetSpin->setRange(-5.00, 5.00);
    m_moldOffsetSpin->setSingleStep(0.10);
    m_moldOffsetSpin->setDecimals(2);
    m_moldOffsetSpin->setValue(0.00);
    m_moldOffsetSpin->setSuffix(QStringLiteral(" mm"));
    moldRow->addWidget(m_moldOffsetSpin, 1);
    root->addLayout(moldRow);

    m_diagBanner = new QLabel(QStringLiteral("Thicken Safe · 0 Clamped Vertices"), this);
    m_diagBanner->setObjectName(QStringLiteral("ThickenDiagBanner"));
    m_diagBanner->setWordWrap(true);
    root->addWidget(m_diagBanner);

    m_clampedList = new QListWidget(this);
    m_clampedList->setObjectName(QStringLiteral("ClampedVertList"));
    m_clampedList->setMaximumHeight(44);
    m_clampedList->hide();
    connect(m_clampedList, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (item) emit locateWorstClampedRequested(item->data(Qt::UserRole).toInt());
    });
    root->addWidget(m_clampedList);

    m_locateWorstBtn = new QPushButton(QStringLiteral("Locate Worst Clamped Vertex"), this);
    m_locateWorstBtn->setObjectName(QStringLiteral("LocateWorstBtn"));
    m_locateWorstBtn->setEnabled(false);
    connect(m_locateWorstBtn, &QPushButton::clicked, this, [this]() {
        if (m_worstVertexIndex >= 0) emit locateWorstClampedRequested(m_worstVertexIndex);
    });
    root->addWidget(m_locateWorstBtn);

    m_p5HintLabel = new QLabel(QStringLiteral("P5: Soft Bevel / Rounded recommended for dense scans."), this);
    m_p5HintLabel->setObjectName(QStringLiteral("SubCaption"));
    m_p5HintLabel->setWordWrap(true);
    root->addWidget(m_p5HintLabel);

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
    root->addLayout(actRow);

    updateDirectionButtons();
    updateRimButtons();
    applyThemeStyle();
    if (QWidget* p = parentWidget(); p && p->rect().isValid()) {
        repositionInParent(p->rect());
    } else {
        adjustSize();
    }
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
            QStringLiteral("Vertex #%1  —  t_local = %2 mm (< 70% t)").arg(vi).arg(tLoc, 0, 'f', 2));
        item->setData(Qt::UserRole, vi);
        m_clampedList->addItem(item);
    }

    if (m_warnClamped && !diag.clampedVertexIndices.empty()) {
        m_diagBanner->setText(
            QStringLiteral("WARN_THICKEN_CLAMPED (%1 verts < 70% t)\nMin T: %2 mm · Mean T: %3 mm")
                .arg(diag.clampedVertexIndices.size()).arg(diag.minThicknessMm, 0, 'f', 2).arg(diag.meanThicknessMm, 0, 'f', 2));
        m_clampedList->show();
        m_locateWorstBtn->setEnabled(m_worstVertexIndex >= 0);
    } else {
        m_diagBanner->setText(
            QStringLiteral("\u2713 Thicken Safe · Min T: %1 mm · Mean T: %2 mm · 0 Clamped")
                .arg(diag.minThicknessMm, 0, 'f', 2).arg(diag.meanThicknessMm, 0, 'f', 2));
        m_clampedList->hide();
        m_locateWorstBtn->setEnabled(false);
    }

    applyThemeStyle();
    if (QWidget* p = parentWidget(); p && p->rect().isValid()) {
        repositionInParent(p->rect());
    } else {
        adjustSize();
    }
}

double SurfaceDiagnosticThickenCard::thicknessMm() const { return m_thicknessSpin ? m_thicknessSpin->value() : 2.50; }
double SurfaceDiagnosticThickenCard::moldClearanceOffsetMm() const { return m_moldOffsetSpin ? m_moldOffsetSpin->value() : 0.0; }
void SurfaceDiagnosticThickenCard::setDarkTheme(bool dark) { m_darkTheme = dark; applyThemeStyle(); }

void SurfaceDiagnosticThickenCard::repositionInParent(const QRect& parentRect)
{
    if (!parentRect.isValid()) return;
    setMaximumHeight(std::max(260, parentRect.height() - 156));
    adjustSize();
    move(12, 52);
    if (isVisible()) raise();
}

void SurfaceDiagnosticThickenCard::updateDirectionButtons()
{
    if (m_inwardBtn) m_inwardBtn->setChecked(m_inward);
    if (m_outwardBtn) m_outwardBtn->setChecked(!m_inward);
}

void SurfaceDiagnosticThickenCard::updateRimButtons()
{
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
            "#SurfaceDiagnosticThickenCard QLabel { color: #E2E8F0; font-size: 8.2pt; background: transparent; }"
            "#CardTitle { color: #5EEAD4; font-weight: 700; font-size: 9.2pt; }"
            "#SubCaption { color: #94A3B8; font-size: 7.5pt; }"
            "#ThickenDiagBanner { background: %1; color: %2; border: 1px solid %3; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 700; }"
            "QListWidget { background: #11161D; color: #FCA5A5; border: 1px solid #7F1D1D; border-radius: 4px; font-size: 7.8pt; }"
            "QDoubleSpinBox { background: #11161D; color: #F8FAFC; border: 1px solid #475569; border-radius: 4px; padding: 2px 5px; }"
            "QPushButton { background: #27303E; color: #E2E8F0; border: 1px solid #475569; border-radius: 5px; padding: 3px 7px; font-size: 8pt; font-weight: 600; }"
            "QPushButton:checked { background: #0284C7; color: #FFFFFF; border-color: #38BDF8; }"
            "QPushButton#PrimaryBtn { background: #0D9488; color: #FFFFFF; border-color: #14B8A6; }"
            "QPushButton#LocateWorstBtn { background: #DC2626; color: #FFFFFF; border-color: #F87171; }"
            "QPushButton#LocateWorstBtn:disabled { background: #27303E; color: #64748B; border-color: #334155; }")
                          .arg(bBg, bFg, bBd));
    } else {
        setStyleSheet(QStringLiteral(
            "#SurfaceDiagnosticThickenCard { background: #FFFFFF; border: 1px solid #CBD5E1; border-radius: 9px; }"
            "#SurfaceDiagnosticThickenCard QLabel { color: #1E293B; font-size: 8.2pt; background: transparent; }"
            "#CardTitle { color: #0F766E; font-weight: 700; font-size: 9.2pt; }"
            "#SubCaption { color: #64748B; font-size: 7.5pt; }"
            "#ThickenDiagBanner { background: %1; color: %2; border: 1px solid %3; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 700; }"
            "QListWidget { background: #FEF2F2; color: #991B1B; border: 1px solid #FCA5A5; border-radius: 4px; font-size: 7.8pt; }"
            "QDoubleSpinBox { background: #FFFFFF; color: #0F172A; border: 1px solid #CBD5E1; border-radius: 4px; padding: 2px 5px; }"
            "QPushButton { background: #F1F5F9; color: #1E293B; border: 1px solid #CBD5E1; border-radius: 5px; padding: 3px 7px; font-size: 8pt; font-weight: 600; }"
            "QPushButton:checked { background: #0284C7; color: #FFFFFF; border-color: #0369A1; }"
            "QPushButton#PrimaryBtn { background: #0D9488; color: #FFFFFF; border-color: #0F766E; }"
            "QPushButton#LocateWorstBtn { background: #DC2626; color: #FFFFFF; border-color: #B91C1C; }"
            "QPushButton#LocateWorstBtn:disabled { background: #F1F5F9; color: #94A3B8; border-color: #CBD5E1; }")
                          .arg(bBg, bFg, bBd));
    }
}

} // namespace TubeCAD::UI
