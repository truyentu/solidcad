// libs/TubeCAD.UI/include/TubeCAD/UI/Shell/ViewportHudOverlay.h
#pragma once

#include <QFrame>
#include <QRect>
#include <QString>

class QLabel;
class QSlider;
class QToolButton;

namespace TubeCAD::UI {

class ViewportHudOverlay : public QFrame {
    Q_OBJECT

public:
    explicit ViewportHudOverlay(QWidget* parent = nullptr);
    ~ViewportHudOverlay() override = default;

    void setStlOpacity(double opacity01);
    double stlOpacity() const;

    void setStlLocked(bool locked);
    bool isStlLocked() const;

    void setCropBoxEnabled(bool enabled);
    bool isCropBoxEnabled() const;

    void setLiveSliceEnabled(bool enabled);
    bool isLiveSliceEnabled() const;

    void setAutoClipEnabled(bool enabled);
    bool isAutoClipEnabled() const;

    void setSketchControlsVisible(bool visible);
    void setSketchNumericEnabled(bool enabled);
    bool isSketchNumericEnabled() const;
    void setSection3DEnabled(bool enabled);
    bool isSection3DEnabled() const;

    void repositionInParent(const QRect& parentRect);

    QSlider* opacitySlider() const { return m_opacitySlider; }
    QLabel* opacityReadoutLabel() const { return m_opacityValueLabel; }
    QToolButton* lockStlButton() const { return m_lockStlButton; }
    QToolButton* cropBoxButton() const { return m_cropBoxButton; }
    QToolButton* liveSliceButton() const { return m_liveSliceButton; }
    QToolButton* autoClipButton() const { return m_autoClipButton; }
    QToolButton* measureButton() const { return m_measureButton; }
    QToolButton* section3DButton() const { return m_section3DButton; }
    QToolButton* massPropsButton() const { return m_massPropsButton; }
    QToolButton* orientButton() const { return m_orientButton; }
    QToolButton* normalToButton() const { return m_normalToButton; }
    QToolButton* sketchNumericButton() const { return m_sketchNumericButton; }

signals:
    void stlOpacityChanged(double opacity01);
    void stlLockToggled(bool locked);
    void cropBoxToggled(bool enabled);
    void liveSliceToggled(bool enabled);
    void autoClipToggled(bool enabled);
    void measureClicked();
    void section3DToggled(bool enabled);
    void massPropsClicked();
    void orientPaletteRequested();
    void normalToRequested();
    void sketchNumericToggled(bool enabled);

private:
    QFrame* createDivider();
    QToolButton* createHudButton(
        const QString& objectName,
        const QString& label,
        const QString& iconName,
        const QString& tooltip,
        bool checkable);

    QSlider* m_opacitySlider = nullptr;
    QLabel* m_opacityValueLabel = nullptr;
    QToolButton* m_lockStlButton = nullptr;
    QToolButton* m_cropBoxButton = nullptr;
    QToolButton* m_liveSliceButton = nullptr;
    QToolButton* m_autoClipButton = nullptr;
    QToolButton* m_measureButton = nullptr;
    QToolButton* m_section3DButton = nullptr;
    QToolButton* m_massPropsButton = nullptr;
    QToolButton* m_orientButton = nullptr;
    QToolButton* m_normalToButton = nullptr;
    QFrame* m_sketchDivider = nullptr;
    QToolButton* m_sketchNumericButton = nullptr;
};

} // namespace TubeCAD::UI
