// src/app/SketchSmartDimensionDriver.h
// Non-blocking multi-entity Smart Dimension FSM, live screen-space preview & inline expression pill driver.
#pragma once

#include <TubeCAD/Model/Sketch/SketchSmartDimensionOps.h>

#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QString>

#include <functional>

class QWidget;
class SketchConstraintController;
class SketchInlineDimModifyPill;
class SketchInteractorStyle;
class SketchVisualizer;

namespace TubeCAD::Model {
class Sketch;
}

class SketchSmartDimensionDriver : public QObject
{
    Q_OBJECT

public:
    enum class State {
        Idle,
        Picked1_Previewing,
        Picked2_Previewing,
        InlineModifyOpen,
        ConflictChoice
    };

    using ActiveSketchProvider = std::function<TubeCAD::Model::Sketch*()>;

    SketchSmartDimensionDriver(QWidget* viewportHost,
                               SketchInteractorStyle* style,
                               SketchVisualizer* visualizer,
                               ActiveSketchProvider sketchProvider,
                               SketchConstraintController* constraintCtrl = nullptr,
                               QObject* parent = nullptr);
    ~SketchSmartDimensionDriver() override;

    void applyTheme(bool dark);
    State state() const noexcept { return m_state; }
    bool hasPendingOperation() const noexcept { return m_state != State::Idle; }
    bool isOrientationLocked() const noexcept { return m_lockedOrientation != TubeCAD::Model::SmartDimOrientation::Auto; }
    const TubeCAD::Model::SmartDimPreview& currentPreview() const noexcept { return m_preview; }
    SketchInlineDimModifyPill* inlinePill() const noexcept { return m_inlinePill; }

    bool handleLeftClick(int screenX, int screenY, double sketchX, double sketchY, bool shiftHeld);
    void handleMouseMove(int screenX, int screenY, double sketchX, double sketchY, bool shiftHeld);
    bool handleRightClick();
    bool handleDoubleClickDimension(int dimId, int screenX, int screenY);
    bool cancelCurrentStep();

    // Headless unit-test helpers
    bool pickEntityForTest(int entityId, double clickX, double clickY, bool shiftHeld);
    void updateCursorForTest(double sketchX, double sketchY, const QPoint& qtPos);
    bool placeAtCursorForTest(double sketchX, double sketchY, const QPoint& qtPos);
    bool submitInlineExpressionForTest(const QString& expr);

signals:
    void statusMessage(const QString& message);
    void dimensionCommitted(int dimId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    class PreviewOverlayWidget;

    QPoint vtkToQtPoint(int vtkX, int vtkY) const;
    bool sketch2DToQt(double u, double v, QPointF& outQt) const;
    void refreshPreviewAt(double sketchX, double sketchY, const QPoint& qtPos);
    void openInlinePillForPlacement(const QPoint& qtPos);
    void onInlineValueConfirmed(double evaluatedValue, const QString& rawExpr);
    void onInlineCancelled();
    void onOverDefinedAction(int actionInt);
    void resetToIdle(bool clearVisHighlight = true);

    QPointer<QWidget> m_viewportHost;
    QPointer<SketchInteractorStyle> m_style;
    QPointer<SketchVisualizer> m_visualizer;
    QPointer<SketchConstraintController> m_constraintCtrl;
    ActiveSketchProvider m_sketchProvider;

    PreviewOverlayWidget* m_previewOverlay = nullptr;
    SketchInlineDimModifyPill* m_inlinePill = nullptr;

    State m_state = State::Idle;
    int m_entity1Id = -1;
    int m_entity2Id = -1;
    double m_entity1ClickX = 0.0;
    double m_entity1ClickY = 0.0;
    bool m_entity1ShiftHeld = false;
    int m_anchorMode1 = 0;
    int m_anchorMode2 = 0;
    TubeCAD::Model::SmartDimOrientation m_lockedOrientation = TubeCAD::Model::SmartDimOrientation::Auto;
    TubeCAD::Model::SmartDimPreview m_preview;
    QPoint m_lastQtPos{200, 200};

    // Editing or conflict-recovery context
    int m_editingDimId = -1;
    int m_lastCommittedDimId = -1;
    double m_beforeEditValue = 0.0;
    bool m_darkTheme = false;
};
