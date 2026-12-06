// src/app/ViewportBoxSelectController.h
// Layer 4 2-direction Box Selection (Window L->R Solid Blue vs Crossing R->L Dashed Green) for 2D Sketch & 3D Part.
#pragma once

#include <TubeCAD/Viewer/Selection/BoxSelectionMath.h>

#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QRect>
#include <QString>

#include <functional>
#include <set>

class FusionShellController;
class SketchFastAssistant;
class SketchFabController;
class SketchInteractorStyle;
class SketchRelationBadgeOverlay;
class SketchSessionController;
class SketchVisualizer;
class SolidToolController;
class VTKViewerWidget;

namespace TubeCAD::Model {
class PartDocument;
class Sketch;
}

class ViewportBoxSelectController : public QObject
{
    Q_OBJECT

public:
    struct Deps {
        QPointer<VTKViewerWidget> vtkWidget;
        QPointer<FusionShellController> fusionShell;
        QPointer<TubeCAD::Model::PartDocument> partDocument;
        QPointer<SketchSessionController> sketchSession;
        QPointer<SketchInteractorStyle> sketchStyle;
        QPointer<SketchVisualizer> sketchVisualizer;
        QPointer<SketchFabController> sketchFab;
        QPointer<SketchFastAssistant> sketchFast;
        QPointer<SolidToolController> solidTools;
        QPointer<SketchRelationBadgeOverlay> badgeOverlay;
    };

    explicit ViewportBoxSelectController(Deps deps, QObject* parent = nullptr);
    ~ViewportBoxSelectController() override;

    void applyTheme(bool dark);
    void cancelDrag();
    void dismissMiniBar();
    bool isDragging() const noexcept { return m_dragging; }
    bool isArmed() const noexcept { return m_armed; }
    const std::set<int>& selectedBodyIds() const noexcept { return m_selectedBodyIds; }

    // Programmatic/testable drag simulation helpers
    bool beginPressAt(const QPoint& qtPos, Qt::KeyboardModifiers mods, bool hitExistingObject);
    bool moveDragTo(const QPoint& qtPos);
    bool releaseDragAt(const QPoint& qtPos, Qt::KeyboardModifiers mods);
    void setSketchSelectionForTest(const std::set<int>& ids);

signals:
    void statusMessage(const QString& message);
    void sketchBoxSelected(int count);
    void solidBodiesBoxSelected(const std::set<int>& bodyIds);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    class RubberbandOverlay;
    class SketchMiniActionBar;

    bool isInSketchMode() const;
    bool canArmSketchBox(const QPoint& qtPos) const;
    bool canArm3DBox(const QPoint& qtPos) const;
    bool projectWorldToQt(double wx, double wy, double wz, TubeCAD::Viewer::ScreenPt& outPt) const;

    std::set<int> querySketchHits(const TubeCAD::Viewer::ScreenRect& rect,
                                  TubeCAD::Viewer::BoxSelectMode mode) const;
    std::set<int> query3DBodyHits(const TubeCAD::Viewer::ScreenRect& rect,
                                  TubeCAD::Viewer::BoxSelectMode mode) const;
    void commitBoxSelection(const QPoint& endQt, Qt::KeyboardModifiers mods);
    void showSketchMiniBarNear(const QPoint& anchorQt, int count);

    Deps m_deps;
    RubberbandOverlay* m_overlay = nullptr;
    SketchMiniActionBar* m_miniBar = nullptr;

    bool m_darkTheme = false;
    bool m_armed = false;
    bool m_dragging = false;
    bool m_dragInSketchMode = false;
    QPoint m_pressQt;
    QPoint m_curQt;
    std::set<int> m_selectedBodyIds;
};
