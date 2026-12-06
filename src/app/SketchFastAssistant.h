// src/app/SketchFastAssistant.h
// INS-SW-02: Auto-relation cursor/committed badges, On-Screen Numeric Input, Centerline, Rectangles & Power Trim.
#pragma once

#include <TubeCAD/Model/Sketch/SketchFastOps.h>

#include <Eigen/Core>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QString>

#include <vector>

class FusionShellController;
class QFrame;
class QLabel;
class QLineEdit;
class QMenu;
class QUndoStack;
class SketchFabController;
class SketchInteractorStyle;
class SketchSessionController;
class VTKViewerWidget;

namespace TubeCAD::Model {
class PartDocument;
class Sketch;
}

class SketchFastAssistant : public QObject
{
    Q_OBJECT
public:
    enum class CustomTool { None, Centerline, CenterRect, ThreePtRect, PowerTrim };

    struct CommittedRelationBadge {
        QPoint screenPos;
        QString glyph;
        bool conflicting = false;
    };

    explicit SketchFastAssistant(
        TubeCAD::Model::PartDocument* partDocument,
        FusionShellController* fusionShell,
        VTKViewerWidget* vtkWidget,
        SketchSessionController* sketchSession,
        SketchFabController* sketchFab,
        SketchInteractorStyle* sketchStyle,
        QUndoStack* undoStack,
        QObject* parent = nullptr);
    ~SketchFastAssistant() override;

    CustomTool activeCustomTool() const noexcept { return m_customTool; }
    bool hasCustomTool() const noexcept { return m_customTool != CustomTool::None; }

public slots:
    void activateCenterlineTool();
    void activateCenterRectTool();
    void activateThreePtRectTool();
    void showRectangleFlyoutMenu();
    void activatePowerTrimTool();
    void clearCustomTool();
    void refreshCommittedBadges();

signals:
    void statusMessage(const QString& message);
    void customToolChanged();
    void committedBadgesRefreshRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    bool cursorToSketch2D(const QPoint& qtLocalPos, Eigen::Vector2d& outPt) const;
    bool sketch2DToScreen(const Eigen::Vector2d& pt2D, QPoint& outQtPos) const;
    std::vector<Eigen::Vector2d> collectExternalConcentricCenters2D() const;
    void updateHoverFeedback(const QPoint& qtPos, bool shiftHeld);
    void updateThreePtRectOverlay();
    void commitNumericPopupInput();
    void onSketchModifiedAutoRel();
    void bindPowerTrimCard();
    void resetNumericFieldStyles();

    QPointer<TubeCAD::Model::PartDocument> m_partDocument;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<SketchSessionController> m_sketchSession;
    QPointer<SketchFabController> m_sketchFab;
    QPointer<SketchInteractorStyle> m_sketchStyle;
    QPointer<QUndoStack> m_undoStack;

    QPointer<QLabel> m_relBadge;
    QPointer<QFrame> m_numericBox;
    QPointer<QLabel> m_numTitle;
    QPointer<QLineEdit> m_val1Edit;
    QPointer<QLineEdit> m_val2Edit;
    QPointer<QWidget> m_trailOverlay;
    QPointer<QMenu> m_rectFlyoutMenu;

    CustomTool m_customTool = CustomTool::None;
    bool m_numericAndAutoRelEnabled = true;
    bool m_keepTrimmedAsConstruction = false;
    bool m_powerTrimClickOnly = false;
    bool m_hasStartPt = false;
    bool m_hasSecondPt = false;
    Eigen::Vector2d m_startPt = Eigen::Vector2d::Zero();
    Eigen::Vector2d m_secondPt = Eigen::Vector2d::Zero();
    Eigen::Vector2d m_curPt = {20.0, 15.0};
    QPoint m_lastMouseQt{200, 200};
    bool m_lastShiftHeld = false;
    bool m_powerTrimDragging = false;
    std::vector<QPoint> m_trimScreenTrail;
    std::vector<Eigen::Vector2d> m_trimSketchTrail;
    size_t m_knownLineCount = 0;
    bool m_suppressAutoRelReentry = false;
    unsigned long m_cameraObserverTag = 0;
};
