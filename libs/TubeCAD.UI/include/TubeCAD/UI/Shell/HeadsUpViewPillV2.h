// libs/TubeCAD.UI/include/TubeCAD/UI/Shell/HeadsUpViewPillV2.h
// Desktop UI Shell v2.1 (UI2-S5): Centered 6-icon Heads-Up View Pill & frosted Scan Lens Popover.
#pragma once

#include <QFrame>
#include <QPointer>
#include <QRect>
#include <QString>

class QCheckBox;
class QLabel;
class QMenu;
class QSlider;
class QToolButton;

namespace TubeCAD::UI {

enum class DisplayStyleMode {
    ShadedWithEdges = 0,
    Shaded = 1,
    Wireframe = 2,
    XRay = 3
};

class ScanLensPopover final : public QFrame {
    Q_OBJECT
public:
    explicit ScanLensPopover(QWidget* parent = nullptr);

    void setStlOpacity(double opacity01);
    double stlOpacity() const;
    void setStlLocked(bool locked);
    bool isStlLocked() const;
    void setCropBoxEnabled(bool enabled);
    void setLiveSliceEnabled(bool enabled);
    void setAutoClipEnabled(bool enabled);
    void setDarkTheme(bool dark);

    void openBelow(QWidget* anchor, const QRect& parentBounds);

signals:
    void stlOpacityChanged(double opacity01);
    void stlLockToggled(bool locked);
    void cropBoxToggled(bool enabled);
    void liveSliceToggled(bool enabled);
    void autoClipToggled(bool enabled);

private:
    QLabel* m_titleLabel = nullptr;
    QLabel* m_opacityValueLabel = nullptr;
    QSlider* m_opacitySlider = nullptr;
    QCheckBox* m_lockCheck = nullptr;
    QCheckBox* m_cropCheck = nullptr;
    QCheckBox* m_sliceCheck = nullptr;
    QCheckBox* m_autoClipCheck = nullptr;
};

class HeadsUpViewPillV2 final : public QFrame {
    Q_OBJECT
public:
    explicit HeadsUpViewPillV2(QWidget* parent = nullptr);

    void repositionInParent(const QRect& parentRect);
    void setDarkTheme(bool dark);

    void setSection3DActive(bool active);
    bool isSection3DActive() const;
    void setDisplayStyle(DisplayStyleMode mode);
    DisplayStyleMode displayStyle() const { return m_displayStyle; }

    void setStlOpacity(double opacity01);
    double stlOpacity() const;
    void setStlLocked(bool locked);
    bool isStlLocked() const;
    void setCropBoxEnabled(bool enabled);
    void setLiveSliceEnabled(bool enabled);
    void setAutoClipEnabled(bool enabled);

    ScanLensPopover* scanLensPopover() const { return m_scanPopover; }
    void toggleScanLensPopover();
    void hideScanLensPopover();
    int iconButtonCount() const { return 6; }

signals:
    void zoomFitRequested();
    void section3DToggled(bool enabled);
    void orientPaletteRequested();
    void normalToRequested();
    void displayStyleChanged(DisplayStyleMode mode);
    void stlOpacityChanged(double opacity01);
    void stlLockToggled(bool locked);
    void cropBoxToggled(bool enabled);
    void liveSliceToggled(bool enabled);
    void autoClipToggled(bool enabled);

private:
    void updateScanLensLabel();

    QToolButton* m_zoomFitBtn = nullptr;
    QToolButton* m_sectionBtn = nullptr;
    QToolButton* m_scanLensBtn = nullptr;
    QToolButton* m_orientBtn = nullptr;
    QToolButton* m_normalBtn = nullptr;
    QToolButton* m_displayStyleBtn = nullptr;
    QMenu* m_displayStyleMenu = nullptr;
    QPointer<ScanLensPopover> m_scanPopover;
    DisplayStyleMode m_displayStyle = DisplayStyleMode::ShadedWithEdges;
    double m_opacity01 = 0.65;
};

} // namespace TubeCAD::UI
