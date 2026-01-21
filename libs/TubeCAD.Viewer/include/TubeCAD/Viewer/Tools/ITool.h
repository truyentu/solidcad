// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/ITool.h
#pragma once

#include <QObject>
#include <Qt>

namespace TubeCAD::Viewer {

/**
 * @brief Base interface for drawing/editing tools
 */
class ITool : public QObject {
    Q_OBJECT

public:
    explicit ITool(QObject* parent = nullptr) : QObject(parent) {}
    virtual ~ITool() = default;

    virtual QString name() const = 0;

    virtual void activate() = 0;
    virtual void deactivate() = 0;

    virtual void onMousePress(int x, int y, Qt::MouseButton button) = 0;
    virtual void onMouseMove(int x, int y) = 0;
    virtual void onMouseRelease(int x, int y, Qt::MouseButton button) = 0;
    virtual void onKeyPress(int key) = 0;

signals:
    void toolCompleted();
    void toolCancelled();
};

} // namespace TubeCAD::Viewer
