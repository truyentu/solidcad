// src/viewer/TubeJunctionBadgeOverlay.h
// Stage B-4 (B4-05): Floating 3D-projected Qt pill badge [Swap | Mode | Gap | Remove] over active tube notch junctions.
#pragma once

#include <TubeCAD/TubeCore/TubeNotchHistory.h>

#include <Eigen/Core>
#include <QFrame>
#include <QPointer>
#include <QString>

class QPushButton;
class VTKViewerWidget;

class TubeJunctionBadgeOverlay : public QFrame
{
    Q_OBJECT

public:
    explicit TubeJunctionBadgeOverlay(VTKViewerWidget* viewerWidget);
    ~TubeJunctionBadgeOverlay() override = default;

    void applyTheme(bool dark);
    void showForJoint(const TubeCAD::TubeCore::NotchJointSpec& joint, int totalJointsOnMember = 1);
    void dismiss();
    void updateProjection();

    int currentJointId() const noexcept { return m_jointId; }

signals:
    void swapRequested(int jointId);
    void cycleModeRequested(int jointId);
    void cycleGapRequested(int jointId);
    void removeRequested(int jointId);

private:
    void applyPillStylesheet();
    static QString modeShortLabel(TubeCAD::TubeCore::NotchJointMode mode);

    QPointer<VTKViewerWidget> m_viewerWidget;
    QPushButton* m_swapBtn = nullptr;
    QPushButton* m_modeBtn = nullptr;
    QPushButton* m_gapBtn = nullptr;
    QPushButton* m_removeBtn = nullptr;

    int m_jointId = -1;
    bool m_darkTheme = false;
    bool m_jointValid = true;
    Eigen::Vector3d m_worldPos = Eigen::Vector3d::Zero();
};
