// libs/TubeCAD.UI/src/Widgets/SheetMetalFoldSimBar.cpp
#include <TubeCAD/UI/Widgets/SheetMetalFoldSimBar.h>

#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace TubeCAD::UI {

// ============================================================================
// SheetMetalFoldSimBar (INS-SW-12 F03 — Q5 Mandatory Advisory Pre-Check)
// ============================================================================

SheetMetalFoldSimBar::SheetMetalFoldSimBar(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("SheetMetalFoldSimBar"));
    setFrameShape(QFrame::NoFrame);
    setFixedWidth(532);
    hide();

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 8, 12, 8);
    root->setSpacing(5);

    // Row 1: Title + Advisory Pre-Check + Punch Switcher + Pct + Close
    auto* r1 = new QHBoxLayout();
    r1->setSpacing(6);

    m_titleLabel = new QLabel(QStringLiteral("Press-Brake Fold Sim (UP-05 | Advisory Pre-Check)"), this);
    m_titleLabel->setObjectName(QStringLiteral("FoldSimTitle"));

    m_gooseneckBtn = new QPushButton(QStringLiteral("Gooseneck"), this);
    m_gooseneckBtn->setObjectName(QStringLiteral("FoldSimGooseneckBtn"));
    m_gooseneckBtn->setCheckable(true);
    m_gooseneckBtn->setChecked(true);
    m_gooseneckBtn->setFixedHeight(20);
    connect(m_gooseneckBtn, &QPushButton::clicked, this, [this]() {
        m_punchType = 0;
        updatePunchButtonStyles();
        emit punchTypeChanged(0);
    });

    m_straightBtn = new QPushButton(QStringLiteral("Straight"), this);
    m_straightBtn->setObjectName(QStringLiteral("FoldSimStraightBtn"));
    m_straightBtn->setCheckable(true);
    m_straightBtn->setFixedHeight(20);
    connect(m_straightBtn, &QPushButton::clicked, this, [this]() {
        m_punchType = 1;
        updatePunchButtonStyles();
        emit punchTypeChanged(1);
    });

    m_pctReadout = new QLabel(QStringLiteral("65% (58.5 deg)"), this);
    m_pctReadout->setObjectName(QStringLiteral("FoldSimPctReadout"));

    m_closeBtn = new QPushButton(QStringLiteral("X"), this);
    m_closeBtn->setObjectName(QStringLiteral("FoldSimCloseBtn"));
    m_closeBtn->setFixedSize(20, 20);
    connect(m_closeBtn, &QPushButton::clicked, this, &SheetMetalFoldSimBar::closeRequested);

    r1->addWidget(m_titleLabel, 1);
    r1->addWidget(m_gooseneckBtn);
    r1->addWidget(m_straightBtn);
    r1->addWidget(m_pctReadout);
    r1->addWidget(m_closeBtn);
    root->addLayout(r1);

    // Row 2: Smooth 0..100% Slider
    m_slider = new QSlider(Qt::Horizontal, this);
    m_slider->setObjectName(QStringLiteral("FoldSimSlider"));
    m_slider->setRange(0, 100);
    m_slider->setValue(65);
    connect(m_slider, &QSlider::valueChanged, this, [this](int val) {
        if (m_updating) return;
        m_progressPct = static_cast<double>(val);
        emit progressChanged(m_progressPct);
    });
    root->addWidget(m_slider);

    // Row 3: Footers (0% Flat Blank | Clearance Status | 100% Folded 3D)
    auto* r3 = new QHBoxLayout();
    r3->setSpacing(6);
    m_leftHint = new QLabel(QStringLiteral("0% Flat Blank"), this);
    m_leftHint->setObjectName(QStringLiteral("FoldSimHint"));
    m_clearanceLabel = new QLabel(QStringLiteral("Clearance +14.2 mm (SAFE)"), this);
    m_clearanceLabel->setObjectName(QStringLiteral("FoldSimClearance"));
    m_clearanceLabel->setAlignment(Qt::AlignCenter);
    m_rightHint = new QLabel(QStringLiteral("100% Folded 3D"), this);
    m_rightHint->setObjectName(QStringLiteral("FoldSimHint"));
    r3->addWidget(m_leftHint);
    r3->addWidget(m_clearanceLabel, 1);
    r3->addWidget(m_rightHint);
    root->addLayout(r3);

    applyThemeStyle();
    adjustSize();
}

void SheetMetalFoldSimBar::setState(const FoldSimBarView& view)
{
    m_updating = true;
    m_progressPct = std::clamp(view.progressPct, 0.0, 100.0);
    m_punchType = std::clamp(view.punchTypeIndex, 0, 1);
    m_hasCollision = view.hasCollision;

    const QString adv = view.advisoryLabel.isEmpty() ? QStringLiteral("Advisory Pre-Check") : view.advisoryLabel;
    m_titleLabel->setText(QStringLiteral("Fold Sim (%1) | %2").arg(adv, view.sequenceSummary));
    m_pctReadout->setText(QStringLiteral("%1% (%2 deg)")
                              .arg(static_cast<int>(std::llround(m_progressPct)))
                              .arg(view.activeBendAngleDeg, 0, 'f', 1));
    if (m_slider) {
        const QSignalBlocker b(m_slider);
        m_slider->setValue(static_cast<int>(std::llround(m_progressPct)));
    }
    if (view.hasCollision) {
        m_clearanceLabel->setText(QStringLiteral("WARN_PUNCH_COLLISION: %1 mm (V%2)")
                                      .arg(view.minClearanceMm, 0, 'f', 1)
                                      .arg(static_cast<int>(std::llround(view.vDieWidthMm))));
    } else {
        const QString clrTxt = (view.minClearanceMm > 1e5)
            ? QStringLiteral("SAFE (V%1)").arg(static_cast<int>(std::llround(view.vDieWidthMm)))
            : QStringLiteral("Clearance +%1 mm SAFE (V%2)")
                  .arg(view.minClearanceMm, 0, 'f', 1)
                  .arg(static_cast<int>(std::llround(view.vDieWidthMm)));
        m_clearanceLabel->setText(clrTxt);
    }
    updatePunchButtonStyles();
    applyThemeStyle();
    m_updating = false;
}

QString SheetMetalFoldSimBar::advisoryLabelText() const
{
    return m_titleLabel ? m_titleLabel->text() : QString();
}

void SheetMetalFoldSimBar::setDarkTheme(bool dark)
{
    m_darkTheme = dark;
    applyThemeStyle();
}

void SheetMetalFoldSimBar::repositionInParent(const QRect& parentRect)
{
    if (!parentRect.isValid()) return;
    const int targetW = std::clamp(parentRect.width() - 180, 360, 560);
    setFixedWidth(targetW);
    adjustSize();
    const int x = std::max(96, (parentRect.width() - width()) / 2);
    const int y = std::max(54, parentRect.height() - height() - 16);
    move(x, y);
    if (isVisible()) raise();
}

void SheetMetalFoldSimBar::updatePunchButtonStyles()
{
    if (m_gooseneckBtn) m_gooseneckBtn->setChecked(m_punchType == 0);
    if (m_straightBtn) m_straightBtn->setChecked(m_punchType == 1);
}

void SheetMetalFoldSimBar::applyThemeStyle()
{
    const QString clrColor = m_hasCollision ? QStringLiteral("#EF4444") : QStringLiteral("#10B981");
    if (m_darkTheme) {
        setStyleSheet(QStringLiteral(
            "#SheetMetalFoldSimBar { background: rgba(15, 23, 42, 240); border: 1.5px solid #0EA5E9; border-radius: 9px; }"
            "#FoldSimTitle { color: #38BDF8; font-size: 11px; font-weight: 700; }"
            "#FoldSimPctReadout { color: #F8FAFC; font-size: 11px; font-weight: 700; }"
            "#FoldSimHint { color: #94A3B8; font-size: 10px; }"
            "#FoldSimClearance { color: %1; font-size: 11px; font-weight: 700; }"
            "#SheetMetalFoldSimBar QPushButton { background: #1E293B; color: #CBD5E1; border: 1px solid #334155; border-radius: 4px; padding: 1px 6px; font-size: 10px; font-weight: 600; }"
            "#SheetMetalFoldSimBar QPushButton:checked { background: #0284C7; color: #FFFFFF; border-color: #38BDF8; }")
                          .arg(clrColor));
    } else {
        setStyleSheet(QStringLiteral(
            "#SheetMetalFoldSimBar { background: rgba(255, 255, 255, 244); border: 1.5px solid #0696D7; border-radius: 9px; }"
            "#FoldSimTitle { color: #0369A1; font-size: 11px; font-weight: 700; }"
            "#FoldSimPctReadout { color: #0F172A; font-size: 11px; font-weight: 700; }"
            "#FoldSimHint { color: #64748B; font-size: 10px; }"
            "#FoldSimClearance { color: %1; font-size: 11px; font-weight: 700; }"
            "#SheetMetalFoldSimBar QPushButton { background: #F1F5F9; color: #334155; border: 1px solid #CBD5E1; border-radius: 4px; padding: 1px 6px; font-size: 10px; font-weight: 600; }"
            "#SheetMetalFoldSimBar QPushButton:checked { background: #0696D7; color: #FFFFFF; border-color: #0284C7; }")
                          .arg(clrColor));
    }
}

// ============================================================================
// PressBrakeDfmHudCard (INS-SW-12 F02 — 4-Rule Live Press-Brake DFM HUD)
// ============================================================================

PressBrakeDfmHudCard::PressBrakeDfmHudCard(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("PressBrakeDfmHudCard"));
    setFrameShape(QFrame::NoFrame);
    setFixedWidth(274);
    hide();

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 8);
    root->setSpacing(4);

    auto* hdr = new QHBoxLayout();
    m_headerLabel = new QLabel(QStringLiteral("Press-Brake Live DFM (4 Rules):"), this);
    m_headerLabel->setObjectName(QStringLiteral("DfmHudTitle"));
    m_closeBtn = new QPushButton(QStringLiteral("X"), this);
    m_closeBtn->setObjectName(QStringLiteral("DfmHudCloseBtn"));
    m_closeBtn->setFixedSize(18, 18);
    connect(m_closeBtn, &QPushButton::clicked, this, &PressBrakeDfmHudCard::closeRequested);
    hdr->addWidget(m_headerLabel, 1);
    hdr->addWidget(m_closeBtn);
    root->addLayout(hdr);

    m_rowsLayout = new QVBoxLayout();
    m_rowsLayout->setContentsMargins(0, 0, 0, 0);
    m_rowsLayout->setSpacing(3);
    root->addLayout(m_rowsLayout);

    applyThemeStyle();
}

void PressBrakeDfmHudCard::setRuleSummaries(const std::vector<PressBrakeDfmRuleSummary>& rules, bool allClear)
{
    m_allClear = allClear;
    while (m_rowsLayout->count() > 0) {
        QLayoutItem* item = m_rowsLayout->takeAt(0);
        if (!item) break;
        if (QWidget* w = item->widget()) { w->hide(); delete w; }
        delete item;
    }
    m_ruleCount = static_cast<int>(rules.size());

    for (const auto& r : rules) {
        auto* rowHost = new QWidget(this);
        auto* rowLay = new QHBoxLayout(rowHost);
        rowLay->setContentsMargins(0, 0, 0, 0);
        rowLay->setSpacing(4);

        const QString prefix = r.passed ? QStringLiteral("[OK] ") : (r.isError ? QStringLiteral("[X] ") : QStringLiteral("[!] "));
        auto* lbl = new QLabel(prefix + r.title, rowHost);
        lbl->setWordWrap(true);
        const QString col = r.passed ? QStringLiteral("#10B981")
                                     : (r.isError ? QStringLiteral("#EF4444") : QStringLiteral("#D97706"));
        lbl->setStyleSheet(QStringLiteral("color:%1; font-size:10px; font-weight:%2;")
                               .arg(col, r.passed ? QStringLiteral("500") : QStringLiteral("700")));
        rowLay->addWidget(lbl, 1);

        if (!r.passed && r.firstViolationIndex >= 0) {
            auto* locBtn = new QPushButton(QStringLiteral("Locate"), rowHost);
            locBtn->setObjectName(QStringLiteral("DfmLocateBtn_%1").arg(r.firstViolationIndex));
            locBtn->setFixedHeight(18);
            const int vIdx = r.firstViolationIndex;
            connect(locBtn, &QPushButton::clicked, this, [this, vIdx]() {
                emit locateViolationRequested(vIdx);
            });
            rowLay->addWidget(locBtn, 0);
        }
        m_rowsLayout->addWidget(rowHost);
    }

    applyThemeStyle();
    if (layout()) layout()->activate();
    const int h = std::max(104, sizeHint().height() + 4);
    setMinimumHeight(h);
    resize(274, h);
}

void PressBrakeDfmHudCard::setDarkTheme(bool dark)
{
    m_darkTheme = dark;
    applyThemeStyle();
}

void PressBrakeDfmHudCard::repositionTopLeft(const QRect& parentRect)
{
    if (!parentRect.isValid()) return;
    if (layout()) layout()->activate();
    const int h = std::max(104, sizeHint().height() + 4);
    resize(274, h);
    move(12, 54); // strictly below HeadsUpViewPillV2 (y=12..46) with zero overlap
    if (isVisible()) raise();
}

void PressBrakeDfmHudCard::applyThemeStyle()
{
    const QString borderCol = m_allClear ? QStringLiteral("#10B981") : QStringLiteral("#EF4444");
    const QString titleCol = m_allClear ? QStringLiteral("#10B981") : QStringLiteral("#DC2626");
    if (m_darkTheme) {
        setStyleSheet(QStringLiteral(
            "#PressBrakeDfmHudCard { background: rgba(15, 23, 42, 236); border: 1.5px solid %1; border-radius: 8px; }"
            "#DfmHudTitle { color: %2; font-size: 11px; font-weight: 700; }"
            "#PressBrakeDfmHudCard QPushButton { background: #1E293B; color: #F8FAFC; border: 1px solid #475569; border-radius: 4px; padding: 1px 6px; font-size: 10px; font-weight: 600; }"
            "#PressBrakeDfmHudCard QPushButton:hover { background: #DC2626; border-color: #EF4444; }")
                          .arg(borderCol, titleCol));
    } else {
        setStyleSheet(QStringLiteral(
            "#PressBrakeDfmHudCard { background: rgba(255, 255, 255, 242); border: 1.5px solid %1; border-radius: 8px; }"
            "#DfmHudTitle { color: %2; font-size: 11px; font-weight: 700; }"
            "#PressBrakeDfmHudCard QPushButton { background: #FEF2F2; color: #B91C1C; border: 1px solid #FCA5A5; border-radius: 4px; padding: 1px 6px; font-size: 10px; font-weight: 600; }"
            "#PressBrakeDfmHudCard QPushButton:hover { background: #DC2626; color: #FFFFFF; }")
                          .arg(borderCol, titleCol));
    }
}

} // namespace TubeCAD::UI
