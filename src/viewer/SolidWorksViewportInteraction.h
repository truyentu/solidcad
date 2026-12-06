/**
 * @file SolidWorksViewportInteraction.h
 * @brief SolidWorks-style 3D/2D viewport mouse navigation, hover pre-selection, click glow, and context menu
 */

#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <Qt>

#include <cmath>
#include <functional>

class DatumManager;
class DatumPointOverlay;
class QEvent;
class QMouseEvent;
class QWheelEvent;
class ReferencePlaneVisualizer;
class VTKViewerWidget;

enum class SolidWorksMouseGesture {
    None,
    Orbit3D,
    Pan3D,
    DollyZoom3D,
    ClickSelect,
    DoubleClickFit,
    ContextMenu
};

struct SolidWorksGestureClassifier {
    static SolidWorksMouseGesture classifyMiddleButton(Qt::KeyboardModifiers mods) noexcept
    {
        if (mods.testFlag(Qt::ControlModifier)) return SolidWorksMouseGesture::Pan3D;
        if (mods.testFlag(Qt::ShiftModifier)) return SolidWorksMouseGesture::DollyZoom3D;
        return SolidWorksMouseGesture::Orbit3D;
    }

    static bool isShortClick(int dxPx, int dyPx, int thresholdPx = 5) noexcept
    {
        return (dxPx * dxPx + dyPx * dyPx) <= (thresholdPx * thresholdPx);
    }

    static bool isDoubleTap(qint64 elapsedMs, int dxPx, int dyPx, qint64 maxMs = 500, int thresholdPx = 10) noexcept
    {
        return elapsedMs >= 0 && elapsedMs <= maxMs && isShortClick(dxPx, dyPx, thresholdPx);
    }

    static bool isPlaneOccludedBySolid(bool hasPlaneHit, bool isBorderOrLabel,
                                       double planeRayDepth, double solidRayDepth,
                                       bool isDefaultBackdropPlane = false) noexcept
    {
        if (!hasPlaneHit) return true;
        if (!std::isfinite(solidRayDepth) || solidRayDepth <= 0.0) return false;
        if (solidRayDepth + 0.5 < planeRayDepth) return true;
        if (!isBorderOrLabel && (isDefaultBackdropPlane || std::abs(solidRayDepth - planeRayDepth) <= 0.5)) return true;
        return false;
    }
};

class SolidWorksViewportInteraction : public QObject
{
    Q_OBJECT

public:
    struct Deps {
        QPointer<VTKViewerWidget> vtkWidget;
        QPointer<ReferencePlaneVisualizer> referencePlaneVisualizer;
        QPointer<DatumPointOverlay> datumPointOverlay;
        QPointer<DatumManager> datumManager;
        std::function<bool()> isWorkbenchToolActive;
        std::function<bool()> isSketchModeActive;
        std::function<bool()> isPendingSketchPlane;
        std::function<QString(int)> planeNameProvider;
    };

    explicit SolidWorksViewportInteraction(Deps deps, QObject* parent = nullptr);
    ~SolidWorksViewportInteraction() override;

    void clearAllSelectionAndHover();

signals:
    void planeClicked(int planeId);
    void planeDoubleClicked(int planeId);
    void planePickedForSketch(int planeId);
    void normalToPlaneRequested(int planeId);
    void togglePlaneVisibilityRequested(int planeId);
    void pointClicked(int pointId);
    void togglePointVisibilityRequested(int pointId);
    void axisClicked(int axisId);
    void toggleAxisVisibilityRequested(int axisId);
    void solidFaceSketchRequested(int vtkScreenX, int vtkScreenY);
    void normalToSolidFaceRequested(int vtkScreenX, int vtkScreenY);
    void solidBodyClicked(const QPoint& viewportPos, int vtkScreenX, int vtkScreenY);
    void selectOtherRequested(const QPoint& viewportPos);
    void emptySpaceClicked();
    void statusHint(const QString& text);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    bool handleMousePress(QMouseEvent* ev);
    bool handleMouseMove(QMouseEvent* ev);
    bool handleMouseRelease(QMouseEvent* ev);
    bool handleMouseDoubleClick(QMouseEvent* ev);
    bool handleWheel(QWheelEvent* ev);
    void handleHoverAt(const QPoint& qtPos);
    void showContextMenuAt(const QPoint& qtPos, const QPoint& globalPos);

    bool isInViewCubeCorner(const QPoint& qtPos) const;
    bool isLegacyPickOrSegmentActive() const;
    void qtToVtkDisplay(const QPoint& qtPos, int& vtkX, int& vtkY) const;
    void applyOrbit(int dx, int dy);
    void applyPan(int dx, int dy);
    void applyDolly(int dy);
    void applyWheelZoomAtCursor(const QPoint& qtPos, int angleDeltaY);

    Deps m_deps;
    SolidWorksMouseGesture m_activeNav = SolidWorksMouseGesture::None;
    QPoint m_lastNavPos;
    QPoint m_mmbPressPos;
    QPoint m_mmbLastTapPos;
    QElapsedTimer m_mmbLastTapTimer;
    bool m_lmbTracking = false;
    QPoint m_lmbPressPos;
    bool m_rmbTracking = false;
    QPoint m_rmbPressPos;
    QElapsedTimer m_hoverTimer;
};
