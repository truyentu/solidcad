/**
 * @file PlaneContextToolbar.h
 * @brief SolidWorks-style floating in-viewport context pill bar for Planes, Solid Faces, Sharp Edges & Finished Sketches
 */

#pragma once

#include <QFrame>
#include <QPointer>
#include <QString>

class QEvent;
class QLabel;
class QPushButton;
class QWidget;

class PlaneContextToolbar : public QFrame
{
    Q_OBJECT

public:
    explicit PlaneContextToolbar(QWidget* viewportParent);
    ~PlaneContextToolbar() override;

    void showForPlane(int planeId, const QString& planeName);
    void showForSolidFace(const QString& faceLabel);
    void showForSolidEdge(const QString& edgeLabel, int activeEdgeMode = 0);
    void showForSketch(int sketchId, const QString& sketchName);
    void setDarkTheme(bool dark);
    void dismiss();

    int activePlaneId() const noexcept { return m_planeId; }
    int activeSketchId() const noexcept { return m_sketchId; }
    bool isSolidFaceMode() const noexcept { return m_mode == TargetMode::SolidFace; }
    bool isSolidEdgeMode() const noexcept { return m_mode == TargetMode::SolidEdge; }
    bool isSketchMode() const noexcept { return m_mode == TargetMode::Sketch; }

signals:
    void sketchRequested(int planeId);
    void normalToRequested(int planeId);
    void sliceStlRequested(int planeId);
    void hidePlaneRequested(int planeId);

    void solidFaceSketchRequested();
    void solidFaceNormalToRequested();
    void solidFaceSliceStlRequested();

    // 0 = Fillet R, 1 = Chamfer D x 45 deg, 2 = Asymmetric Chamfer D1 x D2
    void solidEdgeInstantModeRequested(int modeIndex);

    void sketchEditRequested(int sketchId);
    void sketchExtrudeRequested(int sketchId);
    void sketchCutRequested(int sketchId);
    void sketchNormalToRequested(int sketchId);
    void sketchHideRequested(int sketchId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    enum class TargetMode { None, Plane, SolidFace, SolidEdge, Sketch };
    void repositionInViewport();

    QPointer<QWidget> m_viewport;
    QLabel* m_planeBadge = nullptr;
    QPushButton* m_primaryBtn = nullptr;
    QPushButton* m_extrudeBtn = nullptr;
    QPushButton* m_cutBtn = nullptr;
    QPushButton* m_normalBtn = nullptr;
    QPushButton* m_sliceBtn = nullptr;
    QPushButton* m_hideBtn = nullptr;

    TargetMode m_mode = TargetMode::None;
    int m_planeId = 0;
    int m_sketchId = -1;
};
