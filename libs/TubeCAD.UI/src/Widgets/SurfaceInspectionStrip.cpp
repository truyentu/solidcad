// libs/TubeCAD.UI/src/Widgets/SurfaceInspectionStrip.cpp
#include <TubeCAD/UI/Widgets/SurfaceInspectionStrip.h>

#include <QFrame>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace TubeCAD::UI {

namespace {

QToolButton* makeStripButton(QWidget* parent, const QString& objName,
                             const QString& text, const QString& tooltip)
{
    auto* btn = new QToolButton(parent);
    btn->setObjectName(objName);
    btn->setText(text);
    btn->setToolTip(tooltip);
    btn->setCheckable(true);
    btn->setAutoRaise(false);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setFixedHeight(24);
    return btn;
}

} // namespace

SurfaceInspectionStrip::SurfaceInspectionStrip(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("SurfaceInspectionStrip"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFrameShape(QFrame::NoFrame);
    setFixedHeight(32);
    setMinimumWidth(325);
    hide();

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(6, 3, 6, 3);
    row->setSpacing(4);

    m_boxSmoothBtn = makeStripButton(
        this, QStringLiteral("InspBoxSmoothBtn"),
        QStringLiteral("Smooth [Tab]"),
        QStringLiteral("Toggle Box Cage <-> Smooth Limit surface [Tab] (< 4 ms)"));
    m_boxSmoothBtn->setChecked(true);
    connect(m_boxSmoothBtn, &QToolButton::toggled, this, [this](bool checked) {
        if (m_updating) return;
        setSmoothMode(checked);
    });

    m_heatmapBtn = makeStripButton(
        this, QStringLiteral("InspHeatmapBtn"),
        QStringLiteral("Heatmap [H]"),
        QStringLiteral("Signed Deviation Heatmap [H] (5-band LUT + RMS/P95/Max HUD)"));
    connect(m_heatmapBtn, &QToolButton::toggled, this, [this](bool checked) {
        if (m_updating) return;
        setColorMode(checked ? SurfaceColorOverlayMode::Heatmap : SurfaceColorOverlayMode::None);
    });

    m_zebraBtn = makeStripButton(
        this, QStringLiteral("InspZebraBtn"),
        QStringLiteral("Zebra [Z]"),
        QStringLiteral("Class-A Zebra Reflection Stripes [Z] (< 4 ms)"));
    connect(m_zebraBtn, &QToolButton::toggled, this, [this](bool checked) {
        if (m_updating) return;
        setColorMode(checked ? SurfaceColorOverlayMode::Zebra : SurfaceColorOverlayMode::None);
    });

    m_topoBtn = makeStripButton(
        this, QStringLiteral("InspTopoBtn"),
        QStringLiteral("Topo [T]"),
        QStringLiteral("Topology & Thicken Pre-Check [T] (EV / Self-Intersect / Clamped Vertices)"));
    connect(m_topoBtn, &QToolButton::toggled, this, [this](bool checked) {
        if (m_updating) return;
        setTopoOverlayActive(checked);
    });

    m_draftBtn = makeStripButton(
        this, QStringLiteral("InspDraftBtn"),
        QStringLiteral("Draft"),
        QStringLiteral("Live Mold Draft Angle Map (Red <0 deg / Yellow 0..2 deg / Green >=2 deg)"));
    connect(m_draftBtn, &QToolButton::toggled, this, [this](bool checked) {
        if (m_updating) return;
        setColorMode(checked ? SurfaceColorOverlayMode::DraftAngle : SurfaceColorOverlayMode::None);
    });

    m_metricPill = new QLabel(this);
    m_metricPill->setObjectName(QStringLiteral("InspMetricPill"));
    m_metricPill->setFixedHeight(22);
    m_metricPill->setAlignment(Qt::AlignCenter);
    m_metricPill->hide();

    row->addWidget(m_boxSmoothBtn);
    row->addWidget(m_heatmapBtn);
    row->addWidget(m_zebraBtn);
    row->addWidget(m_topoBtn);
    row->addWidget(m_draftBtn);
    row->addWidget(m_metricPill);

    applyThemeStyle();
    adjustSize();
}

SurfaceInspectionStrip::~SurfaceInspectionStrip()
{
    if (m_heatmapLegend) {
        m_heatmapLegend->hide();
        m_heatmapLegend->deleteLater();
    }
}

void SurfaceInspectionStrip::setSmoothMode(bool smoothLimit)
{
    if (m_smoothMode == smoothLimit) {
        syncButtonStates();
        return;
    }
    m_smoothMode = smoothLimit;
    syncButtonStates();
    emit boxSmoothToggled(m_smoothMode);
}

void SurfaceInspectionStrip::setColorMode(SurfaceColorOverlayMode mode)
{
    const bool changed = (m_colorMode != mode);
    m_colorMode = mode;
    syncButtonStates();
    updateLegendVisibility();
    if (changed) {
        emit colorModeChanged(m_colorMode);
    }
}

void SurfaceInspectionStrip::setTopoOverlayActive(bool active)
{
    if (m_topoActive == active) {
        syncButtonStates();
        return;
    }
    m_topoActive = active;
    syncButtonStates();
    emit topoThickenToggled(m_topoActive);
}

void SurfaceInspectionStrip::setHeatmapStats(double rmsMm, double p95Mm, double maxMm, double rangeMm)
{
    m_heatmapRangeMm = std::max(0.05, rangeMm);
    ensureHeatmapLegend();
    if (m_legendTopLabel) m_legendTopLabel->setText(QStringLiteral("+%1").arg(m_heatmapRangeMm, 0, 'f', 2));
    if (m_legendMidLabel) m_legendMidLabel->setText(QStringLiteral("0.00"));
    if (m_legendBotLabel) m_legendBotLabel->setText(QStringLiteral("-%1 mm").arg(m_heatmapRangeMm, 0, 'f', 2));

    const int sev = (rmsMm <= 0.15) ? 1 : ((rmsMm <= 0.35) ? 2 : 3);
    setCustomMetric(QStringLiteral("RMS %1 · P95 %2 · Max %3 mm")
                        .arg(rmsMm, 0, 'f', 2)
                        .arg(p95Mm, 0, 'f', 2)
                        .arg(maxMm, 0, 'f', 2),
                    sev);
    updateLegendVisibility();
}

void SurfaceInspectionStrip::setDraftStats(double undercutPct, double minDraftDeg,
                                           const QString& pullDirLabel, bool warnUndercut)
{
    const QString dir = pullDirLabel.trimmed().isEmpty() ? QStringLiteral("+Z") : pullDirLabel.trimmed();
    if (warnUndercut) {
        setCustomMetric(QStringLiteral("Draft %1: <0\u00B0 Red %2% (WARN)")
                            .arg(dir)
                            .arg(undercutPct, 0, 'f', 1),
                        3);
    } else {
        setCustomMetric(QStringLiteral("Draft %1: >= %2\u00B0 OK")
                            .arg(dir)
                            .arg(minDraftDeg, 0, 'f', 1),
                        1);
    }
}

void SurfaceInspectionStrip::setKeepOutStats(double minClearanceMm, int violatingVerts, bool glowActive)
{
    const QString tag = glowActive ? QStringLiteral(" [K]") : QString();
    const int sev = (violatingVerts > 0 || minClearanceMm < 0.0) ? 3 : 1;
    setCustomMetric(QStringLiteral("MinClr: %1 mm%2")
                        .arg(minClearanceMm, 0, 'f', 1)
                        .arg(tag),
                    sev);
}

void SurfaceInspectionStrip::setTopoStats(int evCount, int selfIntCount, int clampedCount)
{
    const int sev = (selfIntCount > 0 || clampedCount > 0) ? 3 : 1;
    setCustomMetric(QStringLiteral("Clamped: %1 · Self-Int: %2 · EV: %3")
                        .arg(clampedCount)
                        .arg(selfIntCount)
                        .arg(evCount),
                    sev);
}

void SurfaceInspectionStrip::setCustomMetric(const QString& text, int severity)
{
    m_metricSeverity = std::clamp(severity, 0, 3);
    if (!m_metricPill) return;
    if (text.trimmed().isEmpty()) {
        m_metricPill->hide();
    } else {
        m_metricPill->setText(text);
        m_metricPill->show();
    }
    applyThemeStyle();
    if (m_lastViewportSize.isValid()) {
        repositionInViewport(m_lastViewportSize);
    } else {
        adjustSize();
    }
}

void SurfaceInspectionStrip::clearMetric()
{
    setCustomMetric(QString(), 0);
}

QString SurfaceInspectionStrip::metricHudText() const
{
    return m_metricPill ? m_metricPill->text() : QString();
}

void SurfaceInspectionStrip::setDarkTheme(bool dark)
{
    m_darkTheme = dark;
    applyThemeStyle();
}

void SurfaceInspectionStrip::repositionInViewport(const QSize& viewportSize)
{
    if (!viewportSize.isValid() || viewportSize.width() <= 0 || viewportSize.height() <= 0) return;
    m_lastViewportSize = viewportSize;
    adjustSize();
    const int maxW = std::max(325, viewportSize.width() - 122);
    if (width() > maxW) {
        resize(maxW, 32);
    }
    const int minLeftX = (viewportSize.width() >= 480) ? 110 : 8;
    const int maxLeftX = std::max(minLeftX, viewportSize.width() - width() - 12);
    const int centeredX = (viewportSize.width() - width()) / 2;
    const int x = std::clamp(centeredX, minLeftX, maxLeftX);
    const int y = std::max(54, viewportSize.height() - height() - 10);
    move(x, y);
    if (QWidget* p = parentWidget(); p && isVisibleTo(p)) {
        if (isVisible()) raise();
        if (auto* ghost = p->findChild<QWidget*>(QStringLiteral("CopilotGhostBannerWidget"), Qt::FindDirectChildrenOnly);
            ghost && ghost->isVisibleTo(p) && ghost->geometry().bottom() >= y - 4) {
            ghost->move(ghost->x(), std::max(12, y - ghost->height() - 8));
            if (ghost->isVisible()) ghost->raise();
        }
    }
    repositionLegend(viewportSize);
}

void SurfaceInspectionStrip::showEvent(QShowEvent* event)
{
    QFrame::showEvent(event);
    updateLegendVisibility();
    if (!m_lastEmittedVisible) {
        m_lastEmittedVisible = true;
        emit visibilityChanged(true);
    }
}

void SurfaceInspectionStrip::hideEvent(QHideEvent* event)
{
    QFrame::hideEvent(event);
    if (m_heatmapLegend) m_heatmapLegend->hide();
    if (m_lastEmittedVisible) {
        m_lastEmittedVisible = false;
        emit visibilityChanged(false);
    }
}

void SurfaceInspectionStrip::syncButtonStates()
{
    m_updating = true;
    if (m_boxSmoothBtn) {
        const QSignalBlocker b(m_boxSmoothBtn);
        m_boxSmoothBtn->setChecked(m_smoothMode);
        m_boxSmoothBtn->setText(m_smoothMode ? QStringLiteral("Smooth [Tab]") : QStringLiteral("Box [Tab]"));
    }
    if (m_heatmapBtn) {
        const QSignalBlocker b(m_heatmapBtn);
        m_heatmapBtn->setChecked(m_colorMode == SurfaceColorOverlayMode::Heatmap);
    }
    if (m_zebraBtn) {
        const QSignalBlocker b(m_zebraBtn);
        m_zebraBtn->setChecked(m_colorMode == SurfaceColorOverlayMode::Zebra);
    }
    if (m_topoBtn) {
        const QSignalBlocker b(m_topoBtn);
        m_topoBtn->setChecked(m_topoActive);
    }
    if (m_draftBtn) {
        const QSignalBlocker b(m_draftBtn);
        m_draftBtn->setChecked(m_colorMode == SurfaceColorOverlayMode::DraftAngle);
    }
    m_updating = false;
}

void SurfaceInspectionStrip::ensureHeatmapLegend()
{
    if (m_heatmapLegend || !parentWidget()) return;
    m_heatmapLegend = new QFrame(parentWidget());
    m_heatmapLegend->setObjectName(QStringLiteral("SurfaceHeatmapLegend"));
    m_heatmapLegend->setAttribute(Qt::WA_StyledBackground, true);
    m_heatmapLegend->setFixedSize(64, 156);
    auto* lay = new QVBoxLayout(m_heatmapLegend);
    lay->setContentsMargins(6, 6, 6, 6);
    lay->setSpacing(3);

    m_legendTopLabel = new QLabel(QStringLiteral("+0.50"), m_heatmapLegend);
    m_legendTopLabel->setAlignment(Qt::AlignCenter);
    auto* gradBar = new QFrame(m_heatmapLegend);
    gradBar->setFixedWidth(14);
    gradBar->setFixedHeight(96);
    gradBar->setStyleSheet(QStringLiteral(
        "background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
        "stop:0 #EF4444, stop:0.25 #F59E0B, stop:0.50 #22C55E, stop:0.75 #06B6D4, stop:1 #2563EB);"
        "border-radius: 3px; border: 1px solid rgba(148,163,184,120);"));
    m_legendMidLabel = new QLabel(QStringLiteral("0.00"), m_heatmapLegend);
    m_legendMidLabel->setAlignment(Qt::AlignCenter);
    m_legendBotLabel = new QLabel(QStringLiteral("-0.50 mm"), m_heatmapLegend);
    m_legendBotLabel->setAlignment(Qt::AlignCenter);

    lay->addWidget(m_legendTopLabel);
    lay->addWidget(gradBar, 0, Qt::AlignHCenter);
    lay->addWidget(m_legendMidLabel);
    lay->addWidget(m_legendBotLabel);
    m_heatmapLegend->hide();
    applyThemeStyle();
}

void SurfaceInspectionStrip::updateLegendVisibility()
{
    if (!m_heatmapLegend && m_colorMode == SurfaceColorOverlayMode::Heatmap) {
        ensureHeatmapLegend();
    }
    if (!m_heatmapLegend) return;
    const bool showLegend = isVisible() && (m_colorMode == SurfaceColorOverlayMode::Heatmap);
    m_heatmapLegend->setVisible(showLegend);
    if (showLegend && m_lastViewportSize.isValid()) {
        repositionLegend(m_lastViewportSize);
    }
}

void SurfaceInspectionStrip::repositionLegend(const QSize& viewportSize)
{
    if (!m_heatmapLegend || !m_heatmapLegend->isVisible()) return;
    const int x = std::max(12, viewportSize.width() - m_heatmapLegend->width() - 14);
    const int y = std::clamp((viewportSize.height() - m_heatmapLegend->height()) / 2,
                             60, std::max(60, viewportSize.height() - m_heatmapLegend->height() - 56));
    m_heatmapLegend->move(x, y);
    m_heatmapLegend->raise();
}

void SurfaceInspectionStrip::applyThemeStyle()
{
    QString metricBg = m_darkTheme ? QStringLiteral("#134E4A") : QStringLiteral("#F0FDFA");
    QString metricFg = m_darkTheme ? QStringLiteral("#5EEAD4") : QStringLiteral("#0F766E");
    QString metricBd = m_darkTheme ? QStringLiteral("#14B8A6") : QStringLiteral("#5EEAD4");
    if (m_metricSeverity == 2) {
        metricBg = m_darkTheme ? QStringLiteral("#451A03") : QStringLiteral("#FEF3C7");
        metricFg = m_darkTheme ? QStringLiteral("#FCD34D") : QStringLiteral("#B45309");
        metricBd = m_darkTheme ? QStringLiteral("#D97706") : QStringLiteral("#F59E0B");
    } else if (m_metricSeverity == 3) {
        metricBg = m_darkTheme ? QStringLiteral("#450A0A") : QStringLiteral("#FEE2E2");
        metricFg = m_darkTheme ? QStringLiteral("#FCA5A5") : QStringLiteral("#B91C1C");
        metricBd = m_darkTheme ? QStringLiteral("#EF4444") : QStringLiteral("#F87171");
    }

    if (m_darkTheme) {
        setStyleSheet(QStringLiteral(
            "#SurfaceInspectionStrip { background: rgba(18, 24, 33, 240); border: 1px solid #3F4B5E; border-radius: 10px; }"
            "#SurfaceInspectionStrip QToolButton { background: transparent; color: #CBD5E1; border: 1px solid transparent; border-radius: 6px; padding: 2px 7px; font-size: 8pt; font-weight: 600; }"
            "#SurfaceInspectionStrip QToolButton:hover { background: #2A3444; color: #F8FAFC; border-color: #475569; }"
            "#SurfaceInspectionStrip QToolButton:checked { background: #134E4A; color: #5EEAD4; border-color: #2DD4BF; }"
            "#InspMetricPill { background: %1; color: %2; border: 1px solid %3; border-radius: 6px; padding: 1px 7px; font-size: 7.8pt; font-weight: 700; }")
                          .arg(metricBg, metricFg, metricBd));
        if (m_heatmapLegend) {
            m_heatmapLegend->setStyleSheet(QStringLiteral(
                "#SurfaceHeatmapLegend { background: rgba(18, 24, 33, 236); border: 1px solid #3F4B5E; border-radius: 8px; }"
                "#SurfaceHeatmapLegend QLabel { color: #CBD5E1; font-size: 7.5pt; font-weight: 600; background: transparent; }"));
        }
    } else {
        setStyleSheet(QStringLiteral(
            "#SurfaceInspectionStrip { background: rgba(255, 255, 255, 242); border: 1px solid #CBD5E1; border-radius: 10px; }"
            "#SurfaceInspectionStrip QToolButton { background: transparent; color: #334155; border: 1px solid transparent; border-radius: 6px; padding: 2px 7px; font-size: 8pt; font-weight: 600; }"
            "#SurfaceInspectionStrip QToolButton:hover { background: #E0F2FE; color: #0F172A; border-color: #7DD3FC; }"
            "#SurfaceInspectionStrip QToolButton:checked { background: #CCFBF1; color: #0F766E; border-color: #0D9488; }"
            "#InspMetricPill { background: %1; color: %2; border: 1px solid %3; border-radius: 6px; padding: 1px 7px; font-size: 7.8pt; font-weight: 700; }")
                          .arg(metricBg, metricFg, metricBd));
        if (m_heatmapLegend) {
            m_heatmapLegend->setStyleSheet(QStringLiteral(
                "#SurfaceHeatmapLegend { background: rgba(255, 255, 255, 240); border: 1px solid #CBD5E1; border-radius: 8px; }"
                "#SurfaceHeatmapLegend QLabel { color: #334155; font-size: 7.5pt; font-weight: 600; background: transparent; }"));
        }
    }
}

} // namespace TubeCAD::UI
