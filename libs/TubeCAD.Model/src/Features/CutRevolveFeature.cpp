// libs/TubeCAD.Model/src/Features/CutRevolveFeature.cpp
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Geometry/Math/Plane.h>

#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS.hxx>
#include <gp_Pnt.hxx>
#include <gp_Dir.hxx>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Model {

CutRevolveFeature::CutRevolveFeature(int id)
    : SketchBasedFeature(id)
    , m_axis(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0))
{
    m_name = QString("CutRevolve%1").arg(id);
}

CutRevolveFeature::~CutRevolveFeature() = default;

std::vector<int> CutRevolveFeature::dependencies() const
{
    auto deps = SketchBasedFeature::dependencies();
    if (m_targetBody) {
        deps.push_back(m_targetBody->id());
    }
    return deps;
}

bool CutRevolveFeature::recompute()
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

    // Update axis based on sketch if using sketch axes
    if (m_useSketchXAxis || m_useSketchYAxis) {
        const auto& plane = m_sketch->plane();
        gp_Pnt origin(plane.origin().x(), plane.origin().y(), plane.origin().z());

        if (m_useSketchXAxis) {
            gp_Dir xDir(1, 0, 0);  // Simplified - assumes XY plane
            m_axis = gp_Ax1(origin, xDir);
        } else {
            gp_Dir yDir(0, 1, 0);  // Simplified - assumes XY plane
            m_axis = gp_Ax1(origin, yDir);
        }
    }

    // Convert angle to radians
    double angleRad = m_angle * M_PI / 180.0;

    try {
        // Create revolution tool shape
        BRepPrimAPI_MakeRevol revol(face, m_axis, angleRad);
        if (!revol.IsDone()) {
            setError("Failed to create revolution for cut");
            m_isDirty = false;
            return false;
        }

        TopoDS_Shape toolShape = revol.Shape();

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

void CutRevolveFeature::setTargetBody(IFeature* body)
{
    if (m_targetBody != body) {
        m_targetBody = body;
        m_isDirty = true;
    }
}

void CutRevolveFeature::setAngle(double angleDegrees)
{
    if (m_angle != angleDegrees) {
        m_angle = angleDegrees;
        m_isDirty = true;
    }
}

void CutRevolveFeature::setAxis(double px, double py, double pz,
                                 double dx, double dy, double dz)
{
    m_axis = gp_Ax1(gp_Pnt(px, py, pz), gp_Dir(dx, dy, dz));
    m_useSketchXAxis = false;
    m_useSketchYAxis = false;
    m_isDirty = true;
}

void CutRevolveFeature::useSketchXAxis()
{
    m_useSketchXAxis = true;
    m_useSketchYAxis = false;
    m_isDirty = true;
}

void CutRevolveFeature::useSketchYAxis()
{
    m_useSketchXAxis = false;
    m_useSketchYAxis = true;
    m_isDirty = true;
}

} // namespace TubeCAD::Model
