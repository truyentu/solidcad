// libs/TubeCAD.Model/src/Features/TransformBodyFeature.cpp
#include <TubeCAD/Model/Features/TransformBodyFeature.h>

#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepTools_History.hxx>
#include <BRep_Builder.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax3.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <vector>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;

bool isFiniteVec3(const Geometry::Vector3& v)
{
    return std::isfinite(v.x()) && std::isfinite(v.y()) && std::isfinite(v.z());
}

bool isFinitePnt3(const Geometry::Point3& p)
{
    return std::isfinite(p.x()) && std::isfinite(p.y()) && std::isfinite(p.z());
}

bool buildPlaneAx3(const Geometry::Plane& plane, gp_Ax3& outAx)
{
    const Geometry::Vector3 n = plane.normal();
    const Geometry::Vector3 x = plane.xAxis();
    if (!isFinitePnt3(plane.origin()) || !isFiniteVec3(n) || !isFiniteVec3(x)) return false;
    const double nLen = n.length();
    const double xLen = x.length();
    if (nLen <= 1e-9 || xLen <= 1e-9) return false;
    outAx = gp_Ax3(plane.origin().toOcct(),
                   gp_Dir(n.x() / nLen, n.y() / nLen, n.z() / nLen),
                   gp_Dir(x.x() / xLen, x.y() / xLen, x.z() / xLen));
    return true;
}

} // namespace

TransformBodyFeature::TransformBodyFeature(int id)
    : m_id(id)
    , m_name(QStringLiteral("TransformBody%1").arg(id))
{
}

TransformBodyFeature::~TransformBodyFeature() = default;

std::vector<int> TransformBodyFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_targetBody) deps.push_back(m_targetBody->id());
    return deps;
}

bool TransformBodyFeature::isValid() const
{
    return !m_shape.IsNull() && m_errorMessage.isEmpty();
}

void TransformBodyFeature::setTargetBody(IFeature* targetBody)
{
    if (m_targetBody != targetBody) { m_targetBody = targetBody; m_isDirty = true; }
}

void TransformBodyFeature::setTranslationMm(const Geometry::Vector3& translation)
{
    m_translationMm = translation;
    m_isDirty = true;
}

void TransformBodyFeature::setRotationEulerDeg(const Geometry::Vector3& eulerDeg)
{
    m_rotationEulerDeg = eulerDeg;
    m_isDirty = true;
}

void TransformBodyFeature::setUseCustomPivot(bool useCustom)
{
    if (m_useCustomPivot != useCustom) { m_useCustomPivot = useCustom; m_isDirty = true; }
}

void TransformBodyFeature::setPivotPoint(const Geometry::Point3& pivot)
{
    m_pivotPoint = pivot;
    m_isDirty = true;
}

void TransformBodyFeature::setAlignEnabled(bool enabled)
{
    if (m_alignEnabled != enabled) { m_alignEnabled = enabled; m_isDirty = true; }
}

void TransformBodyFeature::setAlignPlanes(const Geometry::Plane& fromPlane, const Geometry::Plane& toPlane)
{
    m_fromPlane = fromPlane;
    m_toPlane = toPlane;
    m_isDirty = true;
}

void TransformBodyFeature::setAlignFlipNormal(bool flip)
{
    if (m_alignFlipNormal != flip) { m_alignFlipNormal = flip; m_isDirty = true; }
}

void TransformBodyFeature::setPointToPointEnabled(bool enabled)
{
    if (m_pointToPointEnabled != enabled) { m_pointToPointEnabled = enabled; m_isDirty = true; }
}

void TransformBodyFeature::setPointToPoint(const Geometry::Point3& fromPt, const Geometry::Point3& toPt)
{
    m_fromPoint = fromPt;
    m_toPoint = toPt;
    m_isDirty = true;
}

void TransformBodyFeature::setCreateCopy(bool copy)
{
    if (m_createCopy != copy) { m_createCopy = copy; m_isDirty = true; }
}

void TransformBodyFeature::setCopyCount(int count)
{
    const int clamped = std::clamp(count, 1, 64);
    if (m_copyCount != clamped) { m_copyCount = clamped; m_isDirty = true; }
}

bool TransformBodyFeature::recompute()
{
    m_errorMessage.clear();
    m_shape = TopoDS_Shape();
    m_resultBodies.clear();
    m_shapeHistory.clear();

    auto fail = [this](const QString& msg) {
        m_shape = TopoDS_Shape();
        m_resultBodies.clear();
        m_errorMessage = msg;
        m_isDirty = false;
        return false;
    };

    if (!m_targetBody || !m_targetBody->hasShape()) {
        return fail(QStringLiteral("TransformBody requires a valid target body with shape"));
    }
    if (!isFiniteVec3(m_translationMm) || !isFiniteVec3(m_rotationEulerDeg)) {
        return fail(QStringLiteral("TransformBody translation or rotation contains non-finite values"));
    }
    if (m_useCustomPivot && !isFinitePnt3(m_pivotPoint)) {
        return fail(QStringLiteral("TransformBody custom pivot contains non-finite values"));
    }
    if (m_pointToPointEnabled && (!isFinitePnt3(m_fromPoint) || !isFinitePnt3(m_toPoint))) {
        return fail(QStringLiteral("TransformBody point-to-point endpoints contain non-finite values"));
    }

    try {
        const TopoDS_Shape& src = m_targetBody->shape();
        GProp_GProps propsBefore;
        BRepGProp::VolumeProperties(src, propsBefore);
        const double volBefore = std::abs(propsBefore.Mass());
        if (!std::isfinite(volBefore) || volBefore <= 1e-6) {
            return fail(QStringLiteral("TransformBody target body has non-positive volume"));
        }

        gp_Trsf alignTrsf;
        if (m_alignEnabled) {
            gp_Ax3 fromAx;
            gp_Ax3 toAx;
            Geometry::Plane effTo = m_toPlane;
            if (m_alignFlipNormal) {
                const auto n = m_toPlane.normal();
                effTo = Geometry::Plane(m_toPlane.origin(), {-n.x(), -n.y(), -n.z()}, m_toPlane.xAxis());
            }
            if (!buildPlaneAx3(m_fromPlane, fromAx) || !buildPlaneAx3(effTo, toAx)) {
                return fail(QStringLiteral("TransformBody align planes are degenerate"));
            }
            alignTrsf.SetDisplacement(fromAx, toAx);
        }

        gp_Pnt pivotPnt = m_useCustomPivot
            ? m_pivotPoint.toOcct()
            : propsBefore.CentreOfMass().Transformed(alignTrsf);

        const double rxRad = m_rotationEulerDeg.x() * kPi / 180.0;
        const double ryRad = m_rotationEulerDeg.y() * kPi / 180.0;
        const double rzRad = m_rotationEulerDeg.z() * kPi / 180.0;

        // Intrinsic XYZ Euler rotation: R = Rx(rx) * Ry(ry) * Rz(rz) around pivotPnt
        gp_Trsf rotTrsf;
        if (std::abs(rxRad) > 1e-12) {
            gp_Trsf rx;
            rx.SetRotation(gp_Ax1(pivotPnt, gp_Dir(1.0, 0.0, 0.0)), rxRad);
            rotTrsf.Multiply(rx);
        }
        if (std::abs(ryRad) > 1e-12) {
            gp_Trsf ry;
            ry.SetRotation(gp_Ax1(pivotPnt, gp_Dir(0.0, 1.0, 0.0)), ryRad);
            rotTrsf.Multiply(ry);
        }
        if (std::abs(rzRad) > 1e-12) {
            gp_Trsf rz;
            rz.SetRotation(gp_Ax1(pivotPnt, gp_Dir(0.0, 0.0, 1.0)), rzRad);
            rotTrsf.Multiply(rz);
        }

        gp_Vec tVec(m_translationMm.x(), m_translationMm.y(), m_translationMm.z());
        if (m_pointToPointEnabled) {
            tVec += gp_Vec(m_toPoint.x() - m_fromPoint.x(),
                           m_toPoint.y() - m_fromPoint.y(),
                           m_toPoint.z() - m_fromPoint.z());
        }
        gp_Trsf transTrsf;
        transTrsf.SetTranslation(tVec);

        // Step rigid transform: first align, then rotate around pivot/centroid, then translate
        gp_Trsf stepTrsf = transTrsf;
        stepTrsf.Multiply(rotTrsf);
        stepTrsf.Multiply(alignTrsf);

        const int numInstances = m_createCopy ? std::clamp(m_copyCount, 1, 64) : 1;
        gp_Trsf accTrsf;
        for (int k = 1; k <= numInstances; ++k) {
            accTrsf = (k == 1) ? stepTrsf : stepTrsf.Multiplied(accTrsf);
            BRepBuilderAPI_Transform xform(src, accTrsf, Standard_True);
            if (!xform.IsDone() || xform.Shape().IsNull()) {
                return fail(QStringLiteral("TransformBody BRepBuilderAPI_Transform failed on instance %1").arg(k));
            }
            const TopoDS_Shape candidate = xform.Shape();
            if (!TopExp_Explorer(candidate, TopAbs_SOLID).More() ||
                BRepCheck_Analyzer(candidate).IsValid() != Standard_True) {
                return fail(QStringLiteral("TransformBody produced an invalid B-Rep solid on instance %1").arg(k));
            }
            GProp_GProps propsAfter;
            BRepGProp::VolumeProperties(candidate, propsAfter);
            const double volAfter = std::abs(propsAfter.Mass());
            if (!std::isfinite(volAfter) || std::abs(volAfter - volBefore) / volBefore >= 1e-6) {
                return fail(QStringLiteral("TransformBody failed volume preservation check on instance %1").arg(k));
            }
            m_resultBodies.push_back(candidate);
        }

        if (m_resultBodies.size() == 1) {
            m_shapeHistory.propagateAcrossCopy(src, m_targetBody->shapeHistory(), m_resultBodies.front());
            m_shape = m_resultBodies.front();
        } else {
            BRep_Builder builder;
            TopoDS_Compound comp;
            builder.MakeCompound(comp);
            for (const auto& b : m_resultBodies) builder.Add(comp, b);
            m_shape = comp;
        }
    } catch (const Standard_Failure& ex) {
        return fail(QStringLiteral("OCCT TransformBody error: %1").arg(ex.GetMessageString()));
    }

    m_isDirty = false;
    return true;
}

} // namespace TubeCAD::Model
