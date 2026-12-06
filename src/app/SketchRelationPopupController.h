// src/app/SketchRelationPopupController.h
// Coordinates Ctrl+Click & Onshape-style persistent Add Relation selection, floating popup & clickable badges.
#pragma once

#include <TubeCAD/Model/Sketch/SketchRelationOps.h>

#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QString>

#include <functional>
#include <vector>

class FusionShellController;
class QWidget;
class SketchConstraintController;
class SketchInContextRelationPopup;
class SketchInteractorStyle;
class SketchRelationBadgeOverlay;
class SketchVisualizer;
class VTKViewerWidget;

namespace TubeCAD::Model {
class Sketch;
}

class SketchRelationPopupController : public QObject
{
    Q_OBJECT

public:
    using ActiveSketchProvider = std::function<TubeCAD::Model::Sketch*()>;

    SketchRelationPopupController(VTKViewerWidget* vtkWidget,
                                  FusionShellController* fusionShell,
                                  SketchInteractorStyle* style,
                                  SketchVisualizer* visualizer,
                                  SketchConstraintController* constraintCtrl,
                                  ActiveSketchProvider sketchProvider,
                                  QObject* parent = nullptr);
    ~SketchRelationPopupController() override = default;

    void applyTheme(bool dark);
    void setAddRelationMode(bool enabled);
    bool isAddRelationMode() const noexcept { return m_addRelationMode; }

    void refreshBadges();
    void dismissPopup();

    SketchInContextRelationPopup* popup() const noexcept { return m_popup; }
    SketchRelationBadgeOverlay* badgeOverlay() const noexcept { return m_badgeOverlay; }

signals:
    void statusMessage(const QString& message);
    void addRelationModeChanged(bool active);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void onEntitySelectedFromCanvas(int entityId);
    void onRelationTriggered(TubeCAD::Model::SketchRelationKind kind);
    void onBadgeHovered(int constraintId, const std::vector<int>& entityIds);
    void onBadgeDeleteRequested(int constraintId);
    QRect activeCommandCardRectInViewport() const;

    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<SketchInteractorStyle> m_style;
    QPointer<SketchVisualizer> m_visualizer;
    QPointer<SketchConstraintController> m_constraintCtrl;
    ActiveSketchProvider m_sketchProvider;

    SketchInContextRelationPopup* m_popup = nullptr;
    SketchRelationBadgeOverlay* m_badgeOverlay = nullptr;

    bool m_addRelationMode = false;
    QPoint m_lastCursorQt{200, 200};
    std::vector<int> m_orderedSelection;
};
