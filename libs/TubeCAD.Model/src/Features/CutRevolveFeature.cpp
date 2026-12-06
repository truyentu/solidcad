// libs/TubeCAD.Model/src/Features/CutRevolveFeature.cpp
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Geometry/Math/Plane.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRep_Builder.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>

#include <algorithm>
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Model {

namespace {

TopoDS_Shape buildCutProfileShape(const Sketch& sketch, const std::vector<int>& selectedIndices)
{
    if (selectedIndices.empty()) {
        const auto allFaces = sketch.toFaces();
        if (allFaces.empty()) return TopoDS_Shape();
        if (allFaces.size() == 1) return allFaces.front();
        BRep_Builder builder;
        TopoDS_Compound comp;
        builder.MakeCompound(comp);
        for (const TopoDS_Face& f : allFaces) {
            if (!f.IsNull()) builder.Add(comp, f);
        }
        return comp;
    }
    BRep_Builder builder;
    TopoDS_Compound comp;
    builder.MakeCompound(comp);
    int added = 0;
    for (int idx : selectedIndices) {
        const TopoDS_Face f = sketch.toFaceForProfile(idx);
        if (!f.IsNull()) {
            builder.Add(comp, f);
            ++added;
        }
    }
    if (added == 0) return TopoDS_Shape();
    if (added == 1) {
        TopExp_Explorer exp(comp, TopAbs_FACE);
        if (exp.More()) return exp.Current();
    }
    return comp;
}

} // namespace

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
    if (m_targetBody) deps.push_back(m_targetBody->id());
    return deps;
}

bool CutRevolveFeature::recompute()
{
    clearError();
    m_shape = TopoDS_Shape();
    m_shapeHistory.clear();

    if (!m_sketch) {
        setError("No sketch assigned");
        m_isDirty = false;
        return false;
    }
    if (!m_targetBody || !m_targetBody->hasShape()) {
        setError("Target body is missing or has no shape");
        m_isDirty = false;
        return false;
    }
    if (!std::isfinite(m_angle) || m_angle <= 1e-6 || m_angle > 360.0 + 1e-9) {
        setError("Revolution angle must be finite and within (0, 360] degrees");
        m_isDirty = false;
        return false;
    }

    if (m_sketch->isDirty() && !m_sketch->recompute()) {
        setError("Sketch recompute failed: " + m_sketch->errorMessage());
        m_isDirty = false;
        return false;
    }
    if (m_sketch->hostSupportState() != TopoRefState::Valid) {
        setError("WARN_MISSING_TOPOREF: Sketch host support is unresolved: " + m_sketch->errorMessage());
        m_isDirty = false;
        return false;
    }
    if (!m_sketch->isClosed()) {
        setError("Sketch profile is not closed");
        m_isDirty = false;
        return false;
    }

    TopoDS_Shape profileShape = buildCutProfileShape(*m_sketch, m_selectedProfileIndices);
    if (profileShape.IsNull()) {
        setError("Failed to create face from sketch");
        m_isDirty = false;
        return false;
    }

    const double clampedAngle = std::min(m_angle, 360.0);
    const bool fullTurn = std::abs(clampedAngle - 360.0) <= 1e-6;
    const double angleRad = clampedAngle * M_PI / 180.0;

    try {
        if (m_axisSketchLineId >= 0) {
            if (!RevolveFeature::resolveSketchLineAxis(*m_sketch, m_axisSketchLineId, m_axis)) {
                setError(QString("Referenced sketch axis line #%1 is missing or degenerate").arg(m_axisSketchLineId));
                m_isDirty = false;
                return false;
            }
        } else if (m_useAutoCenterline) {
            if (!RevolveFeature::resolveAutoCenterlineAxis(*m_sketch, m_axis)) {
                const auto& pl = m_sketch->plane();
                const auto orig = pl.origin();
                const auto axisVec = pl.yAxis();
                m_axis = gp_Ax1(gp_Pnt(orig.x(), orig.y(), orig.z()),
                                gp_Dir(axisVec.x(), axisVec.y(), axisVec.z()));
            }
        } else if (m_useSketchXAxis || m_useSketchYAxis) {
            const auto& plane = m_sketch->plane();
            const auto orig = plane.origin();
            const auto axisVec = m_useSketchXAxis ? plane.xAxis() : plane.yAxis();
            const double axisLen = axisVec.length();
            if (!std::isfinite(axisLen) || !(axisLen > 1e-9)) {
                setError("Sketch plane axis is degenerate");
                m_isDirty = false;
                return false;
            }
            m_axis = gp_Ax1(gp_Pnt(orig.x(), orig.y(), orig.z()),
                            gp_Dir(axisVec.x(), axisVec.y(), axisVec.z()));
        }

        gp_Ax1 effectiveAxis = m_reverseDirection ? m_axis.Reversed() : m_axis;
        if (!fullTurn && m_midPlane) {
            gp_Trsf preRot;
            preRot.SetRotation(effectiveAxis, -0.5 * angleRad);
            profileShape = BRepBuilderAPI_Transform(profileShape, preRot, Standard_True).Shape();
        }

        TopoDS_Shape toolShape;
        if (fullTurn) {
            // Offset seam away from canonical XY/XZ axes to prevent coincident-seam Boolean failure on cylinders
            gp_Trsf seamRot;
            seamRot.SetRotation(effectiveAxis, 0.37);
            const TopoDS_Shape rotProf = BRepBuilderAPI_Transform(profileShape, seamRot, Standard_True).Shape();
            BRepPrimAPI_MakeRevol revol(rotProf, effectiveAxis, Standard_True);
            if (!revol.IsDone()) {
                setError("Failed to create full revolution for cut");
                m_isDirty = false;
                return false;
            }
            toolShape = revol.Shape();
        } else {
            BRepPrimAPI_MakeRevol revol(profileShape, effectiveAxis, angleRad, Standard_True);
            if (!revol.IsDone()) {
                setError("Failed to create revolution for cut");
                m_isDirty = false;
                return false;
            }
            toolShape = revol.Shape();
        }

        BRepAlgoAPI_Cut cut(m_targetBody->shape(), toolShape);
        cut.SetFuzzyValue(1e-4);
        cut.Build();
        if (!cut.IsDone()) {
            setError("Boolean cut operation failed");
            m_isDirty = false;
            return false;
        }

        const TopoDS_Shape result = cut.Shape();
        TopExp_Explorer solidExp(result, TopAbs_SOLID);
        if (result.IsNull() || !solidExp.More() || !BRepCheck_Analyzer(result).IsValid()) {
            setError("Revolve cut produced an invalid or empty B-Rep solid");
            m_isDirty = false;
            return false;
        }

        GProp_GProps origProps, cutProps;
        BRepGProp::VolumeProperties(m_targetBody->shape(), origProps);
        BRepGProp::VolumeProperties(result, cutProps);
        const double origVol = std::abs(origProps.Mass());
        const double cutVol = std::abs(cutProps.Mass());
        if (!std::isfinite(origVol) || !std::isfinite(cutVol) || (origVol - cutVol) <= 1e-6) {
            m_shape = TopoDS_Shape();
            setError("Cut tool does not intersect target body");
            m_isDirty = false;
            return false;
        }

        m_shapeHistory.propagateFromParent(
            m_targetBody->shape(), m_targetBody->shapeHistory(),
            cut.History(), result, m_id, TopoRole::RevolveFace);
        m_shape = result;
    } catch (const Standard_Failure& e) {
        m_shape = TopoDS_Shape();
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
    if (!std::isfinite(px) || !std::isfinite(py) || !std::isfinite(pz) ||
        !std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(dz)) {
        setError("Revolution axis contains non-finite values");
        return;
    }
    const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!std::isfinite(len) || !(len > 1e-9)) {
        setError("Revolution axis direction is degenerate");
        return;
    }
    try {
        m_axis = gp_Ax1(gp_Pnt(px, py, pz), gp_Dir(dx / len, dy / len, dz / len));
        m_useSketchXAxis = false;
        m_useSketchYAxis = false;
        m_useAutoCenterline = false;
        m_axisSketchLineId = -1;
        m_isDirty = true;
    } catch (const Standard_Failure& e) {
        setError(QString("Invalid revolution axis: %1").arg(e.GetMessageString()));
    }
}

void CutRevolveFeature::useSketchXAxis()
{
    m_useSketchXAxis = true;
    m_useSketchYAxis = false;
    m_useAutoCenterline = false;
    m_axisSketchLineId = -1;
    m_isDirty = true;
}

void CutRevolveFeature::useSketchYAxis()
{
    m_useSketchXAxis = false;
    m_useSketchYAxis = true;
    m_useAutoCenterline = false;
    m_axisSketchLineId = -1;
    m_isDirty = true;
}

void CutRevolveFeature::useAutoCenterline()
{
    m_useSketchXAxis = false;
    m_useSketchYAxis = false;
    m_useAutoCenterline = true;
    m_axisSketchLineId = -1;
    m_isDirty = true;
}

void CutRevolveFeature::useSketchLineAxis(int sketchLineId)
{
    m_useSketchXAxis = false;
    m_useSketchYAxis = false;
    m_useAutoCenterline = false;
    m_axisSketchLineId = sketchLineId;
    if (m_sketch && sketchLineId >= 0) {
        RevolveFeature::resolveSketchLineAxis(*m_sketch, sketchLineId, m_axis);
    }
    m_isDirty = true;
}

void CutRevolveFeature::setMidPlane(bool midPlane)
{
    if (m_midPlane != midPlane) {
        m_midPlane = midPlane;
        m_isDirty = true;
    }
}

void CutRevolveFeature::setReverseDirection(bool reverse)
{
    if (m_reverseDirection != reverse) {
        m_reverseDirection = reverse;
        m_isDirty = true;
    }
}

void CutRevolveFeature::setSelectedProfileIndices(const std::vector<int>& indices)
{
    if (m_selectedProfileIndices != indices) {
        m_selectedProfileIndices = indices;
        m_isDirty = true;
    }
}

} // namespace TubeCAD::Model
