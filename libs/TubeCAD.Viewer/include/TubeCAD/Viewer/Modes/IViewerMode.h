// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/IViewerMode.h
#pragma once

#include <QObject>
#include <Qt>

namespace TubeCAD::Viewer {

class ViewerWidget;

/**
 * @brief Base interface for viewer interaction modes
 */
class IViewerMode : public QObject {
    Q_OBJECT

public:
    explicit IViewerMode(ViewerWidget* viewer, QObject* parent = nullptr)
        : QObject(parent), m_viewer(viewer) {}
    virtual ~IViewerMode() = default;

    virtual QString name() const = 0;

    virtual void activate() = 0;
    virtual void deactivate() = 0;

    virtual void onMousePress(int x, int y, Qt::MouseButton button) = 0;
    virtual void onMouseMove(int x, int y) = 0;
    virtual void onMouseRelease(int x, int y, Qt::MouseButton button) = 0;
    virtual void onKeyPress(int key) = 0;

protected:
    ViewerWidget* viewer() const { return m_viewer; }

signals:
    void modeCompleted();
    void modeCancelled();

private:
    ViewerWidget* m_viewer;
};

} // namespace TubeCAD::Viewer
