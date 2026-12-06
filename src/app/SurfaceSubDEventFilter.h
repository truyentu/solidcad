// src/app/SurfaceSubDEventFilter.h
// LIFO outermost event filter on qApp + VTKViewerWidget isolating SubDEditMode shortcuts & mouse (GB-SF-NEG-04).
#pragma once

#include <QObject>
#include <QPoint>
#include <QPointer>

#include <functional>

class QEvent;
class QKeyEvent;
class QMouseEvent;
class QWheelEvent;
class QWidget;

namespace TubeCAD::AppShell {

class SurfaceSubDEventFilter : public QObject {
    Q_OBJECT
public:
    explicit SurfaceSubDEventFilter(QWidget* mainWindow, QWidget* viewportWidget, QObject* parent = nullptr);
    ~SurfaceSubDEventFilter() override;

    void installLifo();
    void uninstall();

    void setInSubDEditModeCallback(std::function<bool()> cb) { m_inSubDEditCb = std::move(cb); }
    void setHasActiveGhostCallback(std::function<bool()> cb) { m_hasGhostCb = std::move(cb); }
    void setHasActiveSubToolCallback(std::function<bool()> cb) { m_hasSubToolCb = std::move(cb); }
    void setHasActiveDragCallback(std::function<bool()> cb) { m_hasDragCb = std::move(cb); }
    void setHasSelectionCallback(std::function<bool()> cb) { m_hasSelectionCb = std::move(cb); }
    void setLocalUndoCallback(std::function<bool(bool isRedo)> cb) { m_localUndoCb = std::move(cb); }
    void setPopupVisibleChecker(std::function<bool()> cb) { m_extraPopupVisibleCb = std::move(cb); }

    bool isInstalled() const noexcept { return m_installed; }
    int interceptedKeyCount() const noexcept { return m_interceptedKeys; }
    int interceptedMouseMoveCount() const noexcept { return m_interceptedMouseMoves; }
    int interceptedRmbDragCount() const noexcept { return m_interceptedRmbDrags; }
    int escapeLevel4ConsumedCount() const noexcept { return m_escapeLevel4Count; }

signals:
    void filterKeyTriggered(int filterModeIndex); // 0=Any(4), 1=V(5), 2=E(6), 3=F(7)
    void tabDisplayToggleRequested();
    void enterPressedInSubD();
    void escapeCancelDragRequested();
    void escapeCloseSubToolRequested();
    void escapeClearSelectionRequested();
    void escapeIdleHintRequested();
    void additiveKeyChanged(bool held);
    void subDShortcutTriggered(int qtKey); // W, G, C, B, M, K, H, Z, T
    void deleteOrDissolveRequested(bool dissolve);
    void softSelectionWheelSteps(int steps);
    void viewportRmbMenuRequested(const QPoint& globalPos);
    void numericEntryDigitTyped(const QString& digitText);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    bool isTextInputOrPopupActive() const;
    bool isShellOverlayVisible() const;
    bool handleKeyOrOverride(QKeyEvent* ke, bool isOverride);
    bool handleViewportMouseOrWheel(QEvent* event);

    QPointer<QWidget> m_mainWindow;
    QPointer<QWidget> m_viewportWidget;
    bool m_installed = false;

    std::function<bool()> m_inSubDEditCb;
    std::function<bool()> m_hasGhostCb;
    std::function<bool()> m_hasSubToolCb;
    std::function<bool()> m_hasDragCb;
    std::function<bool()> m_hasSelectionCb;
    std::function<bool(bool)> m_localUndoCb;
    std::function<bool()> m_extraPopupVisibleCb;

    bool m_rmbDown = false;
    bool m_rmbDragged = false;
    QPoint m_rmbPressPos;

    int m_interceptedKeys = 0;
    int m_interceptedMouseMoves = 0;
    int m_interceptedRmbDrags = 0;
    int m_escapeLevel4Count = 0;
};

} // namespace TubeCAD::AppShell
