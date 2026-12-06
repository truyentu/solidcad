// src/app/SheetMetalPullMiniBar.cpp
#include "SheetMetalPullMiniBar.h"

#include <TubeCAD/UI/Shell/ThemeManager.h>

#include <QHBoxLayout>
#include <QPushButton>

#include <algorithm>

namespace TubeCAD::AppShell {

SheetMetalPullMiniBar::SheetMetalPullMiniBar(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("SheetMetalPullMiniBar"));
    setFrameShape(QFrame::NoFrame);
    hide();

    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(6, 4, 6, 4);
    lay->setSpacing(4);

    auto makeBtn = [&](const QString& objName, const QString& text, const QString& iconName, const QString& tip) {
        auto* btn = new QPushButton(text, this);
        btn->setObjectName(objName);
        btn->setIcon(TubeCAD::UI::ThemeManager::fusionIcon(iconName, 14));
        btn->setIconSize(QSize(14, 14));
        btn->setToolTip(tip);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFixedHeight(24);
        lay->addWidget(btn);
        return btn;
    };

    m_pullBtn = makeBtn(QStringLiteral("smMiniPullFlange"), QStringLiteral("Pull Flange"), QStringLiteral("sm_edge_flange"),
                        QStringLiteral("Direct Pull selected sheet edge into an Edge Flange (UP-04)"));
    m_hemBtn = makeBtn(QStringLiteral("smMiniAddHem"), QStringLiteral("Add Hem"), QStringLiteral("sm_hem"),
                       QStringLiteral("Fold a Hem on selected sheet edge"));
    m_breakBtn = makeBtn(QStringLiteral("smMiniBreakCorner"), QStringLiteral("Break Corner"), QStringLiteral("sm_corners"),
                         QStringLiteral("Chamfer or fillet sharp outer sheet corners"));
    m_flipBtn = makeBtn(QStringLiteral("smMiniFlipDir"), QStringLiteral("Flip"), QStringLiteral("sm_unfold_fold"),
                        QStringLiteral("Flip fold direction or toggle flat preview"));

    connect(m_pullBtn, &QPushButton::clicked, this, &SheetMetalPullMiniBar::pullFlangeRequested);
    connect(m_hemBtn, &QPushButton::clicked, this, &SheetMetalPullMiniBar::addHemRequested);
    connect(m_breakBtn, &QPushButton::clicked, this, &SheetMetalPullMiniBar::breakCornerRequested);
    connect(m_flipBtn, &QPushButton::clicked, this, &SheetMetalPullMiniBar::flipDirectionRequested);

    applyThemeStyle();
    adjustSize();
}

void SheetMetalPullMiniBar::setEnabledByPreference(bool enabled)
{
    m_enabledByPreference = enabled;
    if (!enabled) hide();
}

void SheetMetalPullMiniBar::setDarkTheme(bool dark)
{
    m_darkTheme = dark;
    applyThemeStyle();
}

void SheetMetalPullMiniBar::showNearViewportCenter(const QRect& parentRect)
{
    if (!m_enabledByPreference || !parentRect.isValid()) { hide(); return; }
    adjustSize();
    const int x = std::max(12, (parentRect.width() - width()) / 2);
    const int y = std::max(54, parentRect.height() - height() - 18);
    move(x, y);
    show();
    raise();
}

void SheetMetalPullMiniBar::showAtViewportPoint(const QPoint& pos, const QRect& parentRect)
{
    if (!m_enabledByPreference || !parentRect.isValid()) { hide(); return; }
    adjustSize();
    const int x = std::clamp(pos.x() - width() / 2, 12, std::max(12, parentRect.width() - width() - 12));
    const int y = std::clamp(pos.y() - height() - 14, 52, std::max(52, parentRect.height() - height() - 12));
    move(x, y);
    show();
    raise();
}

void SheetMetalPullMiniBar::applyThemeStyle()
{
    if (m_darkTheme) {
        setStyleSheet(QStringLiteral(
            "#SheetMetalPullMiniBar { background: rgba(15, 23, 42, 235); border: 1px solid #38BDF8; border-radius: 8px; }"
            "#SheetMetalPullMiniBar QPushButton { background: #1E293B; color: #F1F5F9; border: 1px solid #334155; "
            "border-radius: 5px; padding: 2px 8px; font-size: 11px; font-weight: 600; }"
            "#SheetMetalPullMiniBar QPushButton:hover { background: #0284C7; border-color: #38BDF8; color: #FFFFFF; }"));
    } else {
        setStyleSheet(QStringLiteral(
            "#SheetMetalPullMiniBar { background: rgba(255, 255, 255, 242); border: 1px solid #0696D7; border-radius: 8px; }"
            "#SheetMetalPullMiniBar QPushButton { background: #F8FAFC; color: #0F172A; border: 1px solid #CBD5E1; "
            "border-radius: 5px; padding: 2px 8px; font-size: 11px; font-weight: 600; }"
            "#SheetMetalPullMiniBar QPushButton:hover { background: #0696D7; border-color: #0284C7; color: #FFFFFF; }"));
    }
}

} // namespace TubeCAD::AppShell
