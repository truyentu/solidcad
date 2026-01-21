// libs/TubeCAD.Model/src/Features/CutExtrudeFeature.cpp
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Geometry/Math/Plane.h>

#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <Bnd_Box.hxx>
#include <BRepBndLib.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS.hxx>
#include <gp_Vec.hxx>

namespace TubeCAD::Model {

CutExtrudeFeature::CutExtrudeFeature(int id)
    : SketchBasedFeature(id)
{
    m_name = QString("CutExtrude%1").arg(id);
}

CutExtrudeFeature::~CutExtrudeFeature() = default;

std::vector<int> CutExtrudeFeature::dependencies() const
{
    auto deps = SketchBasedFeature::dependencies();
    if (m_targetBody) {
        deps.push_back(m_targetBody->id());
    }
    return deps;
}

bool CutExtrudeFeature::recompute()
{
    clearError();
    m_shape = TopoDS_Shape();

    if (!m_sketch) {
        setError("No sketch assigned");
        m_isDirty = false;
        return false;
    }

    if (!m_targetBody) {
        setError("No target body assigned");
        m_isDirty = false;
        return false;
    }

    if (!m_targetBody->hasShape()) {
        setError("Target body has no shape");
        m_isDirty = false;
        return false;
    }

    // Ensure sketch is up to date
    if (m_sketch->isDirty()) {
        if (!m_sketch->recompute()) {
            setError("Sketch recompute failed: " + m_sketch->errorMessage());
            m_isDirty = false;
            return false;
        }
    }

    // Check if sketch is closed
    if (!m_sketch->isClosed()) {
        setError("Sketch profile is not closed");
        m_isDirty = false;
        return false;
    }

    // Get face from sketch
    TopoDS_Face face = TopoDS::Face(m_sketch->toFace());
    if (face.IsNull()) {
        setError("Failed to create face from sketch");
        m_isDirty = false;
        return false;
    }

    // Determine extrusion depth
    double extrudeDepth = m_depth;

    if (m_throughAll) {
        // Calculate bounding box of target body
        Bnd_Box bbox;
        BRepBndLib::Add(m_targetBody->shape(), bbox);
        double xmin, ymin, zmin, xmax, ymax, zmax;
        bbox.Get(xmin, ymin, zmin, xmax, ymax, zmax);

        // Use diagonal as through-all depth (conservative)
        double diagonal = std::sqrt(
            (xmax - xmin) * (xmax - xmin) +
            (ymax - ymin) * (ymax - ymin) +
            (zmax - zmin) * (zmax - zmin)
        );
        extrudeDepth = diagonal * 2.0;
    }

    // Determine extrusion direction
    const auto& plane = m_sketch->plane();
    gp_Vec direction(plane.normal().x(), plane.normal().y(), plane.normal().z());

    if (m_flipDirection) {
        direction.Reverse();
    }

    direction = direction * extrudeDepth;

    try {
        // Create the tool shape (extruded profile)
        BRepPrimAPI_MakePrism prism(face, direction);
        if (!prism.IsDone()) {
            setError("Failed to create prism for cut");
            m_isDirty = false;
            return false;
        }

        TopoDS_Shape toolShape = prism.Shape();

        // Perform boolean cut
        BRepAlgoAPI_Cut cut(m_targetBody->shape(), toolShape);
        cut.Build();

        if (!cut.IsDone()) {
            setError("Boolean cut operation failed");
            m_isDirty = false;
            return false;
        }

        m_shape = cut.Shape();

    } catch (const Standard_Failure& e) {
        setError(QString("OCCT error: %1").arg(e.GetMessageString()));
        m_isDirty = false;
        return false;
    }

    m_isDirty = false;
    return true;
}

void CutExtrudeFeature::setTargetBody(IFeature* body)
{
    if (m_targetBody != body) {
        m_targetBody = body;
        m_isDirty = true;
    }
}

void CutExtrudeFeature::setDepth(double depth)
{
    if (m_depth != depth) {
        m_depth = depth;
        m_isDirty = true;
    }
}

void CutExtrudeFeature::setThroughAll(bool throughAll)
{
    if (m_throughAll != throughAll) {
        m_throughAll = throughAll;
        m_isDirty = true;
    }
}

void CutExtrudeFeature::setFlipDirection(bool flip)
{
    if (m_flipDirection != flip) {
        m_flipDirection = flip;
        m_isDirty = true;
    }
}

} // namespace TubeCAD::Model
