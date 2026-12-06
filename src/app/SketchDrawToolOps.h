// src/app/SketchDrawToolOps.h
// Layer 4 SOLIDWORKS 2D Draw & Direct-Drag Controller:
// Line (Click-Drag / A Tangent Arc / Hover-Back / Auto-Close / Double-Click / Undo-per-segment),
// Corner Rect 4-edge preview + H/V, Midpoint Line, 3-Pt Arc, Tangent Arc, Sketch Point, Split Entities, Direct Drag Line/Circle.
#pragma once

#include <TubeCAD/Model/Sketch/SketchDrawAndSplitOps.h>

#include <Eigen/Core>
#include <QElapsedTimer>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QPointer>
#include <QString>

#include <functional>
#include <vector>

class QUndoStack;
class SketchConstraintController;
class SketchFabController;
class SketchFastAssistant;
class SketchInteractorStyle;
class SketchVisualizer;
class VTKViewerWidget;

namespace TubeCAD::Model {
class Sketch;
class SketchPoint;
}

class SketchDrawToolOps : public QObject
{
    Q_OBJECT

public:
    enum class ExtraTool {
        None,
        MidpointLine,
        Arc3Pt,
        ArcTangent,
        SketchPoint,
        SplitEntity
    };

    using ActiveSketchProvider = std::function<TubeCAD::Model::Sketch*()>;

    SketchDrawToolOps(VTKViewerWidget* vtkWidget,
                      SketchInteractorStyle* style,
                      SketchVisualizer* visualizer,
                      SketchFabController* fabCtrl,
                      SketchFastAssistant* fastAssist,
                      SketchConstraintController* constraintCtrl,
                      ActiveSketchProvider sketchProvider,
                      QObject* parent = nullptr);
    ~SketchDrawToolOps() override;

    void applyTheme(bool dark);
    void activateExtraTool(ExtraTool tool);
    void clearExtraTool();
    ExtraTool activeExtraTool() const noexcept { return m_extraTool; }
    QString activeExtraCommandId() const;
    bool hasPendingOperation() const;
    bool cancelCurrentStep();

signals:
    void statusMessage(const QString& message);
    void extraToolChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    class DrawOverlay;

    bool sketch2DToQt(const Eigen::Vector2d& pt2D, QPointF& outQt) const;
    bool qtToSketch2D(const QPointF& qtPos, Eigen::Vector2d& out2D) const;
    bool snapPoint2D(const QPointF& qtPos, Eigen::Vector2d& io2D, int& outSnapPointId) const;
    bool commitMutation(const QString& label, const std::function<bool(TubeCAD::Model::Sketch&)>& fn);
    void resetTransientState();
    void updateOverlayGeometry();
    void setOverlayPreview(const std::vector<std::vector<QPointF>>& polys,
                           const QString& tag, const QPointF& tagPos,
                           bool hasSplit = false, const QPointF& splitPt = {});
    void hideOverlayPreview();

    // Sub-handlers
    bool handleLinePress(const QPointF& qtPos, Qt::KeyboardModifiers mods);
    bool handleLineMove(const QPointF& qtPos, Qt::KeyboardModifiers mods);
    bool handleLineRelease(const QPointF& qtPos);
    bool handleRectPress(const QPointF& qtPos);
    bool handleRectMove(const QPointF& qtPos);
    bool handleExtraPress(const QPointF& qtPos);
    bool handleExtraMove(const QPointF& qtPos);
    bool handleDirectDragPress(const QPointF& qtPos, Qt::KeyboardModifiers mods);
    bool handleDirectDragMove(const QPointF& qtPos);
    bool handleDirectDragRelease();

    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<SketchInteractorStyle> m_style;
    QPointer<SketchVisualizer> m_visualizer;
    QPointer<SketchFabController> m_fabCtrl;
    QPointer<SketchFastAssistant> m_fastAssist;
    QPointer<SketchConstraintController> m_constraintCtrl;
    ActiveSketchProvider m_sketchProvider;

    DrawOverlay* m_overlay = nullptr;
    ExtraTool m_extraTool = ExtraTool::None;
    bool m_darkTheme = false;

    // Upgraded Line / Tangent-Arc chaining state
    bool m_lineChaining = false;
    bool m_lineArcMode = false;
    bool m_linePressedForDrag = false;
    bool m_lineMovedAway = false;
    QPointF m_linePressQt;
    Eigen::Vector2d m_linePress2D{0.0, 0.0};
    int m_chainStartPtId = -1;
    int m_lastPtId = -1;
    int m_lastCurveId = -1;
    Eigen::Vector2d m_lastTangent{1.0, 0.0};
    QElapsedTimer m_lastCommitClock;
    QPointF m_lastCommitQt;

    // Corner Rect / Midpoint Line / 3-Pt Arc / Tangent Arc state
    int m_step = 0;
    Eigen::Vector2d m_p1{0.0, 0.0};
    Eigen::Vector2d m_p2{0.0, 0.0};
    int m_p1Id = -1;
    int m_p2Id = -1;
    int m_tanSrcCurveId = -1;
    int m_tanSrcPtId = -1;
    Eigen::Vector2d m_tanSrcDir{1.0, 0.0};

    // Direct drag Line / Circle state
    enum class DragKind { None, LineBody, CircleRim };
    DragKind m_dragKind = DragKind::None;
    int m_dragEntityId = -1;
    Eigen::Vector2d m_dragStart2D{0.0, 0.0};
    Eigen::Vector2d m_dragOrigA{0.0, 0.0};
    Eigen::Vector2d m_dragOrigB{0.0, 0.0};
    double m_dragOrigRadius = 0.0;
    bool m_dragMoved = false;
};
