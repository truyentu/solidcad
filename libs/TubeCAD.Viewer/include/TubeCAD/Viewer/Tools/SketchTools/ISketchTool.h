// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/SketchTools/ISketchTool.h
#pragma once

#include "../ITool.h"
#include <gp_Pnt2d.hxx>

namespace TubeCAD::Model {
class Sketch;
}

namespace TubeCAD::Viewer {

/**
 * @brief Base for sketch drawing tools
 */
class ISketchTool : public ITool {
    Q_OBJECT

public:
    explicit ISketchTool(QObject* parent = nullptr) : ITool(parent) {}
    virtual ~ISketchTool() = default;

    void setSketch(Model::Sketch* sketch) { m_sketch = sketch; }
    Model::Sketch* sketch() const { return m_sketch; }

protected:
    Model::Sketch* m_sketch = nullptr;
};

} // namespace TubeCAD::Viewer
