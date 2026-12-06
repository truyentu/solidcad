// libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/SurfaceInspectionStrip.h
// Layer 4 INS-SF-03/F03 Bottom-Center 5-Button Surface Inspection Strip (~325x30 px)
// with Radio Color Modes (Heatmap [H] / Zebra [Z] / Draft), independent Box/Smooth [Tab] & Topo [T],
// 5-band Heatmap LUT Legend, adaptive HUD metric pill, dual-theme frosted pill & 0 px^2 overlap.
#pragma once

#include <QFrame>
#include <QPointer>
#include <QSize>
#include <QString>

class QLabel;
class QToolButton;

namespace TubeCAD::UI {

enum class SurfaceColorOverlayMode : int {
    None = 0,
    Heatmap = 1,
    Zebra = 2,
    DraftAngle = 3
};

class SurfaceInspectionStrip final : public QFrame {
    Q_OBJECT

public:
    explicit SurfaceInspectionStrip(QWidget* parent = nullptr);
    ~SurfaceInspectionStrip() override;

    void setSmoothMode(bool smoothLimit);
    bool isSmoothMode() const noexcept { return m_smoothMode; }

    void setColorMode(SurfaceColorOverlayMode mode);
    SurfaceColorOverlayMode colorMode() const noexcept { return m_colorMode; }

    void setTopoOverlayActive(bool active);
    bool isTopoOverlayActive() const noexcept { return m_topoActive; }

    void setHeatmapStats(double rmsMm, double p95Mm, double maxMm, double rangeMm = 0.50);
    void setDraftStats(double undercutPct, double minDraftDeg, const QString& pullDirLabel, bool warnUndercut);
    void setKeepOutStats(double minClearanceMm, int violatingVerts, bool glowActive);
    void setTopoStats(int evCount, int selfIntCount, int clampedCount);
    void setCustomMetric(const QString& text, int severity = 0); // 0=Info, 1=Safe, 2=Warn, 3=Error
    void clearMetric();

    QString metricHudText() const;
    QFrame* heatmapLegendWidget() const noexcept { return m_heatmapLegend; }

    void setDarkTheme(bool dark);
    bool isDarkTheme() const noexcept { return m_darkTheme; }

    void repositionInViewport(const QSize& viewportSize);

signals:
    void boxSmoothToggled(bool smoothLimit);
    void colorModeChanged(TubeCAD::UI::SurfaceColorOverlayMode mode);
    void topoThickenToggled(bool enabled);
    void visibilityChanged(bool visible);

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void syncButtonStates();
    void updateLegendVisibility();
    void applyThemeStyle();
    void ensureHeatmapLegend();
    void repositionLegend(const QSize& viewportSize);

    QToolButton* m_boxSmoothBtn = nullptr;
    QToolButton* m_heatmapBtn = nullptr;
    QToolButton* m_zebraBtn = nullptr;
    QToolButton* m_topoBtn = nullptr;
    QToolButton* m_draftBtn = nullptr;
    QLabel* m_metricPill = nullptr;

    QPointer<QFrame> m_heatmapLegend;
    QLabel* m_legendTopLabel = nullptr;
    QLabel* m_legendMidLabel = nullptr;
    QLabel* m_legendBotLabel = nullptr;

    bool m_smoothMode = true;
    SurfaceColorOverlayMode m_colorMode = SurfaceColorOverlayMode::None;
    bool m_topoActive = false;
    bool m_darkTheme = false;
    bool m_updating = false;
    bool m_lastEmittedVisible = false;
    int m_metricSeverity = 0;
    double m_heatmapRangeMm = 0.50;
    QSize m_lastViewportSize;
};

} // namespace TubeCAD::UI
