// src/app/StageB4JunctionBadgeController.h
// Stage B-4 (B4-05): Coordinates TubeJunctionBadgeOverlay lifecycle, camera re-projection, and undoable joint edits.
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class FusionShellController;
class QUndoStack;
class TubeFrameController;
class TubeJunctionBadgeOverlay;
class VTKViewerWidget;

namespace TubeCAD::AppShell {

class StageB4JunctionBadgeController : public QObject
{
    Q_OBJECT

public:
    struct Deps {
        QPointer<VTKViewerWidget> vtkWidget;
        QPointer<FusionShellController> fusionShell;
        QPointer<TubeFrameController> tubeFrameController;
        QPointer<QUndoStack> undoStack;
        std::function<void(const QString&)> statusCallback;
    };

    explicit StageB4JunctionBadgeController(Deps deps, QObject* parent = nullptr);
    ~StageB4JunctionBadgeController() override = default;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void refreshBadge();
    void applyJointEdit(int jointId, const QString& action);
    void emitStatus(const QString& msg) const;

    Deps m_deps;
    QPointer<TubeJunctionBadgeOverlay> m_badge;
    int m_selectedMemberId = -1;
};

} // namespace TubeCAD::AppShell
