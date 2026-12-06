// src/viewer/TubeJunctionBadgeOverlay.cpp
// Stage B-4 (B4-05): Floating 3D Junction Badge [⇄ | ID-Cope | Gap 0.5 | ✕] projected via vtkRenderer::WorldToDisplay.
#include "TubeJunctionBadgeOverlay.h"

#include "VTKViewerWidget.h"

#include <vtkRenderer.h>

#include <QHBoxLayout>
#include <QPushButton>

#include <algorithm>
#include <cmath>

TubeJunctionBadgeOverlay::TubeJunctionBadgeOverlay(VTKViewerWidget* viewerWidget)
    : QFrame(viewerWidget)
    , m_viewerWidget(viewerWidget)
{
    setObjectName(QStringLiteral("TubeJunctionBadgeOverlay"));
    setFrameShape(QFrame::StyledPanel);
    setAttribute(Qt::WA_StyledBackground, true);
    hide();

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(6, 4, 6, 4);
    row->setSpacing(4);

    m_swapBtn = new QPushButton(QStringLiteral("\u21C4"), this);
    m_swapBtn->setObjectName(QStringLiteral("JunctionBadgeSwapBtn"));
    m_swapBtn->setToolTip(QStringLiteral("Swap Branch and Header tubes at this junction"));
    m_swapBtn->setCursor(Qt::PointingHandCursor);

    m_modeBtn = new QPushButton(QStringLiteral("ID-Cope"), this);
    m_modeBtn->setObjectName(QStringLiteral("JunctionBadgeModeBtn"));
    m_modeBtn->setToolTip(QStringLiteral("Cycle notch mode: ID-Cope \u2192 OD-Cope \u2192 Miter"));
    m_modeBtn->setCursor(Qt::PointingHandCursor);

    m_gapBtn = new QPushButton(QStringLiteral("Gap 0.0"), this);
    m_gapBtn->setObjectName(QStringLiteral("JunctionBadgeGapBtn"));
    m_gapBtn->setToolTip(QStringLiteral("Cycle weld gap: 0.0 \u2192 0.5 \u2192 1.0 mm"));
    m_gapBtn->setCursor(Qt::PointingHandCursor);

    m_removeBtn = new QPushButton(QStringLiteral("\u2715"), this);
    m_removeBtn->setObjectName(QStringLiteral("JunctionBadgeRemoveBtn"));
    m_removeBtn->setToolTip(QStringLiteral("Remove this parametric notch joint"));
    m_removeBtn->setCursor(Qt::PointingHandCursor);

    row->addWidget(m_swapBtn);
    row->addWidget(m_modeBtn);
    row->addWidget(m_gapBtn);
    row->addWidget(m_removeBtn);

    connect(m_swapBtn, &QPushButton::clicked, this, [this]() {
        if (m_jointId > 0) emit swapRequested(m_jointId);
    });
    connect(m_modeBtn, &QPushButton::clicked, this, [this]() {
        if (m_jointId > 0) emit cycleModeRequested(m_jointId);
    });
    connect(m_gapBtn, &QPushButton::clicked, this, [this]() {
        if (m_jointId > 0) emit cycleGapRequested(m_jointId);
    });
    connect(m_removeBtn, &QPushButton::clicked, this, [this]() {
        if (m_jointId > 0) emit removeRequested(m_jointId);
    });

    applyTheme(false);
}

QString TubeJunctionBadgeOverlay::modeShortLabel(TubeCAD::TubeCore::NotchJointMode mode)
{
    switch (mode) {
    case TubeCAD::TubeCore::NotchJointMode::CopeLaserOd: return QStringLiteral("OD-Cope");
    case TubeCAD::TubeCore::NotchJointMode::Miter:       return QStringLiteral("Miter");
    default:                                             return QStringLiteral("ID-Cope");
    }
}

void TubeJunctionBadgeOverlay::applyTheme(bool dark)
{
    m_darkTheme = dark;
    applyPillStylesheet();
}

void TubeJunctionBadgeOverlay::applyPillStylesheet()
{
    const QString bg = m_darkTheme ? QStringLiteral("rgba(18, 25, 38, 236)") : QStringLiteral("rgba(255, 255, 255, 244)");
    const QString border = !m_jointValid
        ? QStringLiteral("#EF4444")
        : (m_darkTheme ? QStringLiteral("#38BDF8") : QStringLiteral("#0284C7"));
    const QString fg = m_darkTheme ? QStringLiteral("#F1F5F9") : QStringLiteral("#0F172A");
    const QString btnBg = m_darkTheme ? QStringLiteral("#1E293B") : QStringLiteral("#F1F5F9");
    const QString btnHover = m_darkTheme ? QStringLiteral("#334155") : QStringLiteral("#E2E8F0");
    const QString delHover = QStringLiteral("#EF4444");

    setStyleSheet(QStringLiteral(
        "#TubeJunctionBadgeOverlay {"
        "  background: %1; border: 1.5px solid %2; border-radius: 14px;"
        "}"
        "#TubeJunctionBadgeOverlay QPushButton {"
        "  background: %3; color: %4; border: none; border-radius: 9px;"
        "  padding: 3px 8px; font-size: 11px; font-weight: 600;"
        "}"
        "#TubeJunctionBadgeOverlay QPushButton:hover { background: %5; }"
        "#JunctionBadgeRemoveBtn:hover { background: %6; color: #FFFFFF; }")
        .arg(bg, border, btnBg, fg, btnHover, delHover));
}

void TubeJunctionBadgeOverlay::showForJoint(const TubeCAD::TubeCore::NotchJointSpec& joint, int totalJointsOnMember)
{
    m_jointId = joint.jointId;
    m_jointValid = joint.valid;
    m_worldPos = joint.junctionPointWorld;

    QString modeText = modeShortLabel(joint.mode);
    if (!joint.valid) modeText = QStringLiteral("\u26A0 ") + modeText;
    else if (totalJointsOnMember > 1) modeText += QStringLiteral(" (1/%1)").arg(totalJointsOnMember);
    m_modeBtn->setText(modeText);
    m_gapBtn->setText(QStringLiteral("Gap %1").arg(joint.weldGapMm, 0, 'f', 1));

    const QString tip = joint.valid
        ? QStringLiteral("Joint #%1: Branch #%2 \u2192 Header #%3")
              .arg(joint.jointId).arg(joint.branchMemberId).arg(joint.headerMemberId)
        : QStringLiteral("Joint #%1 invalid: %2").arg(joint.jointId).arg(joint.diagnostic);
    setToolTip(tip);

    applyPillStylesheet();
    adjustSize();
    updateProjection();
    show();
    raise();
}

void TubeJunctionBadgeOverlay::dismiss()
{
    m_jointId = -1;
    hide();
}

void TubeJunctionBadgeOverlay::updateProjection()
{
    if (m_jointId <= 0 || !m_viewerWidget) return;
    vtkRenderer* ren = m_viewerWidget->getRenderer();
    if (!ren || !m_worldPos.allFinite()) return;

    ren->SetWorldPoint(m_worldPos.x(), m_worldPos.y(), m_worldPos.z(), 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0.0, 0.0, 0.0};
    ren->GetDisplayPoint(dp);

    const int* renSize = ren->GetSize();
    const int pw = std::max(1, m_viewerWidget->width());
    const int ph = std::max(1, m_viewerWidget->height());
    const double renW = (renSize && renSize[0] > 0) ? double(renSize[0]) : double(pw);
    const double renH = (renSize && renSize[1] > 0) ? double(renSize[1]) : double(ph);

    const double sx = double(pw) / renW;
    const double sy = double(ph) / renH;

    const int bw = std::max(sizeHint().width(), width());
    const int bh = std::max(sizeHint().height(), height());
    int px = static_cast<int>(std::lround(dp[0] * sx)) - bw / 2;
    int py = static_cast<int>(std::lround((renH - dp[1]) * sy)) - bh - 14;

    // Keep clear of top bar, bottom HUD, and right-side FloatingCommandCard margin
    px = std::clamp(px, 14, std::max(14, pw - bw - 14));
    py = std::clamp(py, 48, std::max(48, ph - bh - 64));
    move(px, py);
}
