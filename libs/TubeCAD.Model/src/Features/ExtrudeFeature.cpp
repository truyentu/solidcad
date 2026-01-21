// libs/TubeCAD.Model/src/Features/ExtrudeFeature.cpp
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Geometry/Math/Plane.h>

#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS.hxx>
#include <gp_Vec.hxx>
#include <gp_Dir.hxx>

namespace TubeCAD::Model {

ExtrudeFeature::ExtrudeFeature(int id)
    : SketchBasedFeature(id)
    , m_customDirection(0, 0, 1)
{
    m_name = QString("Extrude%1").arg(id);
}

ExtrudeFeature::~ExtrudeFeature() = default;

bool ExtrudeFeature::recompute()
{
    clearError();
    m_shape = TopoDS_Shape();

    if (!m_sketch) {
        setError("No sketch assigned");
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

    // Determine extrusion direction
    gp_Vec direction;
    const auto& plane = m_sketch->plane();

    switch (m_directionMode) {
    case ExtrudeDirection::Normal:
        direction = gp_Vec(plane.normal().x(),
                           plane.normal().y(),
                           plane.normal().z()) * m_depth;
        break;

    case ExtrudeDirection::Symmetric:
        // Will do two extrusions
        direction = gp_Vec(plane.normal().x(),
                           plane.normal().y(),
                           plane.normal().z()) * m_depth;
        break;

    case ExtrudeDirection::Custom:
        direction = m_customDirection * m_depth;
        break;
    }

    // Create the extrusion
    try {
        if (m_directionMode == ExtrudeDirection::Symmetric) {
            // Symmetric: extrude in both directions
            gp_Vec dir1(plane.normal().x(), plane.normal().y(), plane.normal().z());
            gp_Vec dir2 = dir1.Reversed();

            BRepPrimAPI_MakePrism prism1(face, dir1 * m_depth);
            if (!prism1.IsDone()) {
                setError("Failed to create first prism");
                m_isDirty = false;
                return false;
            }

            // For symmetric, we need both directions
            BRepPrimAPI_MakePrism prism2(face, dir2 * m_depth2);
            if (!prism2.IsDone()) {
                setError("Failed to create second prism");
                m_isDirty = false;
                return false;
            }

            // Fuse the two prisms
            // For now, just use the first one - proper fusion requires BRepAlgoAPI_Fuse
            m_shape = prism1.Shape();
        } else {
            BRepPrimAPI_MakePrism prism(face, direction);
            if (!prism.IsDone()) {
                setError("Failed to create prism");
                m_isDirty = false;
                return false;
            }

            m_shape = prism.Shape();
        }
    } catch (const Standard_Failure& e) {
        setError(QString("OCCT error: %1").arg(e.GetMessageString()));
        m_isDirty = false;
        return false;
    }

    m_isDirty = false;
    return true;
}

void ExtrudeFeature::setDepth(double depth)
{
    if (m_depth != depth) {
        m_depth = depth;
        m_isDirty = true;
    }
}

void ExtrudeFeature::setDepth2(double depth)
{
    if (m_depth2 != depth) {
        m_depth2 = depth;
        m_isDirty = true;
    }
}

void ExtrudeFeature::setDirectionMode(ExtrudeDirection mode)
{
    if (m_directionMode != mode) {
        m_directionMode = mode;
        m_isDirty = true;
    }
}

void ExtrudeFeature::setCustomDirection(double x, double y, double z)
{
    m_customDirection = gp_Vec(x, y, z);
    if (m_customDirection.Magnitude() > 1e-6) {
        m_customDirection.Normalize();
    }
    m_isDirty = true;
}

void ExtrudeFeature::setDraftAngle(double angle)
{
    if (m_draftAngle != angle) {
        m_draftAngle = angle;
        m_isDirty = true;
    }
}

} // namespace TubeCAD::Model
