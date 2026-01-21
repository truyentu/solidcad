// libs/TubeCAD.Model/src/Features/SketchBasedFeature.cpp
#include <TubeCAD/Model/Features/SketchBasedFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRepBuilderAPI_MakeFace.hxx>
#include <TopoDS_Wire.hxx>
#include <TopoDS_Face.hxx>

namespace TubeCAD::Model {

SketchBasedFeature::SketchBasedFeature(int id)
    : m_id(id)
{
    m_name = QString("Feature%1").arg(id);
}

SketchBasedFeature::~SketchBasedFeature() = default;

std::vector<int> SketchBasedFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_sketch) {
        deps.push_back(m_sketch->id());
    }
    return deps;
}

bool SketchBasedFeature::isValid() const
{
    return m_errorMessage.isEmpty() && !m_shape.IsNull();
}

void SketchBasedFeature::setSketch(Sketch* sketch)
{
    if (m_sketch != sketch) {
        m_sketch = sketch;
        m_isDirty = true;
    }
}

TopoDS_Shape SketchBasedFeature::getSketchFace() const
{
    if (!m_sketch) {
        return TopoDS_Shape();
    }

    if (!m_sketch->isClosed()) {
        return TopoDS_Shape();
    }

    return m_sketch->toFace();
}

void SketchBasedFeature::setError(const QString& message)
{
    m_errorMessage = message;
}

void SketchBasedFeature::clearError()
{
    m_errorMessage.clear();
}

} // namespace TubeCAD::Model
