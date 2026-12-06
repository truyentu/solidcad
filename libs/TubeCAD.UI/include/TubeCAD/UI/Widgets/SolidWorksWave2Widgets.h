// libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/SolidWorksWave2Widgets.h
// INS-SW-05 & Wave 2 UI Overlays: SelectOtherPopup, MouseGestureWheelOverlay, Instant3DRulerOverlay (with Quick-Edit).
#pragma once

#include <TubeCAD/Viewer/Selection/SelectionArbitrator.h>

#include <QFrame>
#include <QPoint>
#include <QPointer>
#include <QString>
#include <QWidget>

#include <array>
#include <unordered_set>
#include <vector>

class QLabel;
class QLineEdit;
class QVBoxLayout;

namespace TubeCAD::UI {

/**
 * @brief Floating SOLIDWORKS-style "Select Other" ray-hit disambiguation popup (INS-SW-05 F01).
 */
class SelectOtherPopup : public QFrame {
    Q_OBJECT
public:
    explicit SelectOtherPopup(QWidget* parent = nullptr);
    ~SelectOtherPopup() override = default;

    void showCandidates(const std::vector<Viewer::PickCandidate>& candidates,
                        const QPoint& anchorParentPos);
    int candidateCount() const { return static_cast<int>(m_candidates.size()); }
    int highlightedIndex() const { return m_highlightedIdx; }

signals:
    void candidateHighlighted(int index);
    void candidateSelected(int index);
    void candidateHideToggled(int index, bool hidden);
    void popupClosed();

protected:
    void hideEvent(QHideEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void rebuildRows();
    void setHighlightedRow(int idx);

    QVBoxLayout* m_rowsLayout = nullptr;
    QWidget* m_rowsHost = nullptr;
    QLabel* m_titleLabel = nullptr;
    std::vector<Viewer::PickCandidate> m_candidates;
    std::vector<QWidget*> m_rowWidgets;
    std::unordered_set<int> m_hiddenIndices;
    int m_highlightedIdx = 0;
};

struct GestureWheelSector {
    QString commandId;
    QString shortLabel;
    QString badgeGlyph;
};

/**
 * @brief Translucent 8-Way SOLIDWORKS Mouse Gesture radial wheel overlay (INS-SW-05 F02).
 */
class MouseGestureWheelOverlay : public QWidget {
    Q_OBJECT
public:
    explicit MouseGestureWheelOverlay(QWidget* parent = nullptr);
    ~MouseGestureWheelOverlay() override = default;

    void openWheel(const QPoint& centerInParent, bool sketchMode);
    void updateCursorPos(const QPoint& posInParent);
    QString finishGesture();

    bool isSketchRing() const { return m_sketchMode; }
    int activeSector() const { return m_activeSector; }
    static std::array<GestureWheelSector, 8> ringSectors(bool sketchMode);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QPoint m_origin{300, 300};
    QPoint m_cursor{300, 300};
    bool m_sketchMode = false;
    int m_activeSector = -1;
};

/**
 * @brief Transparent viewport overlay painting Instant3D drag arrow + graduated ruler + Direct Keyboard Quick-Edit.
 */
class Instant3DRulerOverlay : public QWidget {
    Q_OBJECT
public:
    explicit Instant3DRulerOverlay(QWidget* parent = nullptr);
    ~Instant3DRulerOverlay() override;

    void setHandleState(const QPoint& baseScreenPx,
                        const QPoint& tipScreenPx,
                        double currentValueMm,
                        const QString& featureLabel,
                        bool dragging,
                        const QString& unitSuffix = QStringLiteral("mm"));
    void setSecondaryHandleState(const QPoint& baseScreenPx,
                                 const QPoint& tipScreenPx,
                                 double currentValue,
                                 const QString& featureLabel,
                                 bool dragging,
                                 const QString& unitSuffix = QStringLiteral("mm"));
    void clearSecondaryHandle();
    void setSafeViewportRect(const QRect& safeRect);
    void setDarkTheme(bool dark);
    bool isDarkTheme() const noexcept { return m_dark; }
    void clearHandle();

    // Direct Keyboard Numeric Quick-Edit (SOLIDWORKS Quick Edit + Shapr3D inline pill)
    void beginInlineEdit(bool secondary = false, const QString& initialText = QString());
    bool isInlineEditing() const noexcept { return m_editingInline; }
    bool isEditingSecondary() const noexcept { return m_editingSecondary; }
    bool commitInlineEdit();
    void cancelInlineEdit();
    bool hitTestPillOnly(const QPoint& posInParent, bool* outIsSecondary = nullptr) const;

    bool isHandleActive() const { return m_active; }
    bool isSecondaryHandleActive() const { return m_secActive; }
    QPoint baseScreenPos() const { return m_paintedBasePx; }
    QPoint tipScreenPos() const { return m_paintedTipPx; }
    QPoint secondaryBaseScreenPos() const { return m_secPaintedBasePx; }
    QPoint secondaryTipScreenPos() const { return m_secPaintedTipPx; }
    QRect effectiveSafeRect() const;
    QRect paintedRulerBounds() const { return m_paintedRulerBounds; }
    QRect lastPillRect() const { return m_lastPillRect; }
    QRect secondaryPillRect() const { return m_secLastPillRect; }
    double currentValueMm() const { return m_valueMm; }
    double secondaryValue() const { return m_secValue; }
    bool hitTestHandle(const QPoint& posInParent, int radiusPx = 22) const;
    bool hitTestSecondaryHandle(const QPoint& posInParent, int radiusPx = 22) const;

signals:
    void inlineValueSubmitted(bool isSecondary, double value);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void recomputeLayout();
    void repositionInlineEdit();

    bool m_active = false;
    bool m_dragging = false;
    QPoint m_basePx{0, 0};
    QPoint m_tipPx{0, 0};
    QPoint m_paintedBasePx{0, 0};
    QPoint m_paintedTipPx{0, 0};
    QPoint m_paintedRulerEndPx{0, 0};
    QRect m_explicitSafeRect;
    QRect m_paintedRulerBounds;
    QRect m_lastPillRect;
    double m_valueMm = 20.0;
    QString m_label;
    QString m_unitSuffix = QStringLiteral("mm");

    bool m_secActive = false;
    bool m_secDragging = false;
    QPoint m_secBasePx{0, 0};
    QPoint m_secTipPx{0, 0};
    QPoint m_secPaintedBasePx{0, 0};
    QPoint m_secPaintedTipPx{0, 0};
    QPoint m_secPaintedRulerEndPx{0, 0};
    QRect m_secLastPillRect;
    double m_secValue = 0.0;
    QString m_secLabel;
    QString m_secUnitSuffix = QStringLiteral("mm");

    QPointer<QLineEdit> m_inlineEdit;
    bool m_editingInline = false;
    bool m_editingSecondary = false;
    bool m_dark = false;
};

} // namespace TubeCAD::UI
