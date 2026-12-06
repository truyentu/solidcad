// libs/TubeCAD.Model/src/Features/RevolveFeature.cpp
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchWireBuilder.h>
#include <TubeCAD/Geometry/Math/Plane.h>

#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRep_Builder.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Ax1.hxx>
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

bool hasValidSolid(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return false;
    TopExp_Explorer solidExp(shape, TopAbs_SOLID);
    if (!solidExp.More()) return false;
    return BRepCheck_Analyzer(shape).IsValid() == Standard_True;
}

TopoDS_Shape buildProfileSourceShape(const Sketch& sketch, const std::vector<int>& selectedIndices)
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

RevolveFeature::RevolveFeature(int id)
    : SketchBasedFeature(id)
    , m_axis(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0))
{
    m_name = QString("Revolve%1").arg(id);
}

RevolveFeature::~RevolveFeature() = default;

bool RevolveFeature::resolveSketchLineAxis(const Sketch& sketch, int sketchLineId, gp_Ax1& outAxis)
{
    ISketchEntity* ent = sketch.entity(sketchLineId);
    if (!ent || ent->type() != SketchEntityType::Line) return false;
    const auto* ln = static_cast<const SketchLine*>(ent);
    if (!ln->startPoint() || !ln->endPoint()) return false;

    const auto& pl = sketch.plane();
    const Geometry::Point3 p0 = pl.toWorld3D(ln->startPoint()->x(), ln->startPoint()->y());
    const Geometry::Point3 p1 = pl.toWorld3D(ln->endPoint()->x(), ln->endPoint()->y());
    const Geometry::Vector3 dir = p1 - p0;
    const double len = dir.length();
    if (!std::isfinite(len) || len <= 1e-7) return false;

    outAxis = gp_Ax1(gp_Pnt(p0.x(), p0.y(), p0.z()),
                     gp_Dir(dir.x() / len, dir.y() / len, dir.z() / len));
    return true;
}

bool RevolveFeature::resolveAutoCenterlineAxis(const Sketch& sketch, gp_Ax1& outAxis)
{
    for (const SketchLine* ln : sketch.lines()) {
        if (ln && ln->isConstruction() && resolveSketchLineAxis(sketch, ln->id(), outAxis)) {
            return true;
        }
    }
    return false;
}

bool RevolveFeature::recompute()
{
    clearError();
    m_shape = TopoDS_Shape();
    m_shapeHistory.clear();

    if (!m_sketch) {
        setError("No sketch assigned");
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

    if (!m_thinSpec.enabled && !m_sketch->isClosed()) {
        setError("Sketch profile is not closed");
        m_isDirty = false;
        return false;
    }

    std::vector<BuiltProfileFace> builtProfiles;
    std::vector<TopoDS_Face> thinFaces;
    TopoDS_Shape profileShape;
    if (m_thinSpec.enabled) {
        QString thinErr;
        thinFaces = ExtrudeDraftAndThinOps::buildThinProfileFaces(*m_sketch, m_thinSpec, &thinErr);
        if (thinFaces.empty()) {
            setError(thinErr.isEmpty() ? QStringLiteral("Thin Revolve failed to build ribbon") : thinErr);
            m_isDirty = false;
            return false;
        }
        BRep_Builder builder;
        TopoDS_Compound comp;
        builder.MakeCompound(comp);
        for (size_t i = 0; i < thinFaces.size(); ++i) {
            BuiltProfileFace bp;
            bp.profileIndex = static_cast<int>(i);
            bp.face = thinFaces[i];
            builtProfiles.push_back(bp);
            builder.Add(comp, thinFaces[i]);
        }
        profileShape = (thinFaces.size() == 1ULL) ? TopoDS_Shape(thinFaces.front()) : TopoDS_Shape(comp);
    } else {
        const auto allBuilt = SketchWireBuilder::buildAllFacesWithProvenance(*m_sketch);
        for (const auto& bp : allBuilt) {
            if (bp.face.IsNull()) continue;
            if (!m_selectedProfileIndices.empty() &&
                std::find(m_selectedProfileIndices.begin(), m_selectedProfileIndices.end(), bp.profileIndex) ==
                    m_selectedProfileIndices.end()) {
                continue;
            }
            builtProfiles.push_back(bp);
        }
        if (builtProfiles.size() == 1) {
            profileShape = builtProfiles.front().face;
        } else if (builtProfiles.size() > 1) {
            BRep_Builder builder;
            TopoDS_Compound comp;
            builder.MakeCompound(comp);
            for (const auto& bp : builtProfiles) builder.Add(comp, bp.face);
            profileShape = comp;
        } else {
            profileShape = buildProfileSourceShape(*m_sketch, m_selectedProfileIndices);
        }
    }
    if (profileShape.IsNull()) {
        setError("Failed to create face from sketch");
        m_isDirty = false;
        return false;
    }

    const double clampedA2 = (std::isfinite(m_angle2) && m_angle2 > 1e-6 && !m_midPlane) ? std::min(m_angle2, 360.0) : 0.0;
    const double clampedAngle = std::min(m_angle + clampedA2, 360.0);
    const bool fullTurn = std::abs(clampedAngle - 360.0) <= 1e-7;
    const double angleRad = clampedAngle * M_PI / 180.0;

    try {
        if (m_axisSketchLineId >= 0) {
            if (!resolveSketchLineAxis(*m_sketch, m_axisSketchLineId, m_axis)) {
                setError(QString("Referenced sketch axis line #%1 is missing or degenerate").arg(m_axisSketchLineId));
                m_isDirty = false;
                return false;
            }
        } else if (m_useAutoCenterline) {
            if (!resolveAutoCenterlineAxis(*m_sketch, m_axis)) {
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
        if (m_thinSpec.enabled) {
            QString axErr;
            if (!ExtrudeDraftAndThinOps::checkThinFacesClearOfAxis(thinFaces, m_sketch->plane(), effectiveAxis, &axErr)) {
                setError(axErr);
                m_isDirty = false;
                return false;
            }
        }
        const double preRotAngleRad = (!fullTurn && m_midPlane) ? (-0.5 * angleRad) : ((!fullTurn && clampedA2 > 1e-6) ? (-clampedA2 * M_PI / 180.0) : 0.0);
        if (std::abs(preRotAngleRad) > 1e-9) {
            gp_Trsf preRot;
            preRot.SetRotation(effectiveAxis, preRotAngleRad);
            BRepBuilderAPI_Transform xform(profileShape, preRot, Standard_True);
            profileShape = xform.Shape();
            for (auto& bp : builtProfiles) {
                try {
                    const TopoDS_Shape modF = xform.ModifiedShape(bp.face);
                    if (!modF.IsNull() && modF.ShapeType() == TopAbs_FACE) {
                        bp.face = TopoDS::Face(modF);
                    }
                    for (auto& [edge, entId] : bp.edgeSketchIds) {
                        (void)entId;
                        if (edge.IsNull()) continue;
                        const TopoDS_Shape modE = xform.ModifiedShape(edge);
                        if (!modE.IsNull() && modE.ShapeType() == TopAbs_EDGE) {
                            edge = TopoDS::Edge(modE);
                        }
                    }
                } catch (const Standard_Failure&) {
                }
            }
        }

        TopoDS_Shape result;
        if (fullTurn) {
            BRepPrimAPI_MakeRevol revol(profileShape, effectiveAxis, Standard_False);
            if (!revol.IsDone()) {
                setError("Failed to create full revolution");
                m_isDirty = false;
                return false;
            }
            for (const auto& bp : builtProfiles) {
                m_shapeHistory.recordRevolProvenance(
                    m_id, bp.profileIndex, bp.face, bp.edgeSketchIds, revol, bp.outerAnchorEntityId);
            }
            result = revol.Shape();
        } else {
            BRepPrimAPI_MakeRevol revol(profileShape, effectiveAxis, angleRad, Standard_False);
            if (!revol.IsDone()) {
                setError("Failed to create partial revolution");
                m_isDirty = false;
                return false;
            }
            for (const auto& bp : builtProfiles) {
                m_shapeHistory.recordRevolProvenance(
                    m_id, bp.profileIndex, bp.face, bp.edgeSketchIds, revol, bp.outerAnchorEntityId);
            }
            result = revol.Shape();
        }

        if (m_mergeResult && m_mergeTargetFeature && !m_mergeTargetFeature->isSuppressed() && m_mergeTargetFeature->hasShape()) {
            BRepAlgoAPI_Fuse fuse;
            TopTools_ListOfShape fa, ft;
            fa.Append(m_mergeTargetFeature->shape());
            ft.Append(result);
            fuse.SetArguments(fa);
            fuse.SetTools(ft);
            fuse.SetFuzzyValue(1e-4);
            fuse.SetNonDestructive(Standard_True);
            fuse.Build();
            if (fuse.IsDone() && hasValidSolid(fuse.Shape())) {
                FeatureShapeHistory revHist = std::move(m_shapeHistory);
                m_shapeHistory.clear();
                m_shapeHistory.propagateFromParent(
                    m_mergeTargetFeature->shape(), m_mergeTargetFeature->shapeHistory(), fuse.History(), fuse.Shape());
                m_shapeHistory.mergeToolProvenance(result, revHist, fuse.History(), fuse.Shape());
                result = fuse.Shape();
            }
        }

        if (!hasValidSolid(result)) {
            setError("Revolution produced an invalid or empty B-Rep solid");
            m_isDirty = false;
            return false;
        }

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

void RevolveFeature::setAngle(double angleDegrees)
{
    if (m_angle != angleDegrees) {
        m_angle = angleDegrees;
        m_isDirty = true;
    }
}

void RevolveFeature::setAxis(double px, double py, double pz,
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

void RevolveFeature::useSketchXAxis()
{
    m_useSketchXAxis = true;
    m_useSketchYAxis = false;
    m_useAutoCenterline = false;
    m_axisSketchLineId = -1;
    m_isDirty = true;
}

void RevolveFeature::useSketchYAxis()
{
    m_useSketchXAxis = false;
    m_useSketchYAxis = true;
    m_useAutoCenterline = false;
    m_axisSketchLineId = -1;
    m_isDirty = true;
}

void RevolveFeature::useAutoCenterline()
{
    m_useSketchXAxis = false;
    m_useSketchYAxis = false;
    m_useAutoCenterline = true;
    m_axisSketchLineId = -1;
    m_isDirty = true;
}

void RevolveFeature::useSketchLineAxis(int sketchLineId)
{
    m_useSketchXAxis = false;
    m_useSketchYAxis = false;
    m_useAutoCenterline = false;
    m_axisSketchLineId = sketchLineId;
    if (m_sketch && sketchLineId >= 0) {
        resolveSketchLineAxis(*m_sketch, sketchLineId, m_axis);
    }
    m_isDirty = true;
}

void RevolveFeature::setMidPlane(bool midPlane)
{
    if (m_midPlane != midPlane) {
        m_midPlane = midPlane;
        m_isDirty = true;
    }
}

void RevolveFeature::setReverseDirection(bool reverse)
{
    if (m_reverseDirection != reverse) {
        m_reverseDirection = reverse;
        m_isDirty = true;
    }
}

void RevolveFeature::setSelectedProfileIndices(const std::vector<int>& indices)
{
    if (m_selectedProfileIndices != indices) {
        m_selectedProfileIndices = indices;
        m_isDirty = true;
    }
}

std::vector<int> RevolveFeature::dependencies() const
{
    auto deps = SketchBasedFeature::dependencies();
    if (m_mergeTargetFeature) deps.push_back(m_mergeTargetFeature->id());
    return deps;
}

} // namespace TubeCAD::Model
