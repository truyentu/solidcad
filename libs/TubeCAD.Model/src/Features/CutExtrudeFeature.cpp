// libs/TubeCAD.Model/src/Features/CutExtrudeFeature.cpp
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchWireBuilder.h>
#include <TubeCAD/Geometry/Math/Plane.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model {

namespace {

bool hasValidSolid(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return false;
    TopExp_Explorer solidExp(shape, TopAbs_SOLID);
    if (!solidExp.More()) return false;
    return BRepCheck_Analyzer(shape).IsValid() == Standard_True;
}

void setErrMsg(QString* out, const QString& msg)
{
    if (out) *out = msg;
}

double computeTargetSpan(const TopoDS_Shape& targetShape, const Geometry::Plane& plane)
{
    if (targetShape.IsNull()) return 200.0;
    Bnd_Box bbox;
    BRepBndLib::Add(targetShape, bbox);
    if (bbox.IsVoid()) return 200.0;
    double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
    bbox.Get(x0, y0, z0, x1, y1, z1);
    const double diag = std::max(10.0, std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0) + (z1 - z0) * (z1 - z0)));
    const double planeOff = std::abs(plane.signedDistance(
        Geometry::Point3(0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1))));
    return std::max(diag, planeOff + diag) + 5.0;
}

struct CutInterval {
    double zStart = 0.0;
    double zEnd = 10.0;
};

CutInterval computeCutInterval(
    CutEndCondition cond, ExtrudeDirection dirMode, double fromOffsetMm,
    double depth, double depth2, double span)
{
    const double base = fromOffsetMm;
    if (cond == CutEndCondition::ThroughAllBoth) {
        return {base - span, base + 2.0 * span};
    }
    if (cond == CutEndCondition::ThroughAll) {
        const double leadIn = (std::abs(base) <= 1e-6) ? 0.5 : 0.0;
        return {base - leadIn, base + span + 2.0};
    }
    if (dirMode == ExtrudeDirection::Symmetric) {
        return {base - 0.5 * depth, base + 0.5 * depth};
    }
    if (dirMode == ExtrudeDirection::TwoSides) {
        return {base - depth2, base + depth};
    }
    // Blind Normal: slight -0.5mm lead-in only when starting directly on sketch plane (fromOffset == 0)
    // to prevent coplanar boolean tangency artifacts on face-hosted sketches.
    const double leadIn = (std::abs(base) <= 1e-6) ? 0.5 : 0.0;
    return {base - leadIn, base + depth};
}

TopoDS_Shape buildTargetSlabBox(
    const TopoDS_Shape& targetShape,
    const Geometry::Plane& plane,
    const gp_Vec& unitDir,
    const CutInterval& iv)
{
    Bnd_Box bbox;
    BRepBndLib::Add(targetShape, bbox);
    if (bbox.IsVoid()) return TopoDS_Shape();
    double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
    bbox.Get(x0, y0, z0, x1, y1, z1);

    const gp_Vec uVec(plane.xAxis().x(), plane.xAxis().y(), plane.xAxis().z());
    const gp_Vec vVec(plane.yAxis().x(), plane.yAxis().y(), plane.yAxis().z());
    const gp_Pnt orig(plane.origin().x(), plane.origin().y(), plane.origin().z());

    double uMin = 1e30, uMax = -1e30, vMin = 1e30, vMax = -1e30;
    const double xs[2] = {x0, x1}, ys[2] = {y0, y1}, zs[2] = {z0, z1};
    for (double cx : xs) {
        for (double cy : ys) {
            for (double cz : zs) {
                const gp_Vec rel(orig, gp_Pnt(cx, cy, cz));
                const double u = rel.Dot(uVec);
                const double v = rel.Dot(vVec);
                uMin = std::min(uMin, u); uMax = std::max(uMax, u);
                vMin = std::min(vMin, v); vMax = std::max(vMax, v);
            }
        }
    }
    const double pad = 25.0;
    uMin -= pad; uMax += pad;
    vMin -= pad; vMax += pad;

    const auto ptAt = [&](double u, double v, double z) {
        return gp_Pnt(
            orig.X() + u * uVec.X() + v * vVec.X() + z * unitDir.X(),
            orig.Y() + u * uVec.Y() + v * vVec.Y() + z * unitDir.Y(),
            orig.Z() + u * uVec.Z() + v * vVec.Z() + z * unitDir.Z());
    };

    BRepBuilderAPI_MakePolygon poly(
        ptAt(uMin, vMin, iv.zStart),
        ptAt(uMax, vMin, iv.zStart),
        ptAt(uMax, vMax, iv.zStart),
        ptAt(uMin, vMax, iv.zStart),
        Standard_True);
    if (!poly.IsDone()) return TopoDS_Shape();
    BRepBuilderAPI_MakeFace mkFace(poly.Wire(), Standard_True);
    if (!mkFace.IsDone()) return TopoDS_Shape();
    const double len = iv.zEnd - iv.zStart;
    if (len <= 1e-6) return TopoDS_Shape();
    BRepPrimAPI_MakePrism slab(mkFace.Face(), unitDir * len, Standard_False);
    return slab.IsDone() ? slab.Shape() : TopoDS_Shape();
}

std::vector<BuiltProfileFace> collectSelectedProfiles(
    const Sketch& sketch,
    const std::vector<int>& selectedIndices,
    QString* errorOut)
{
    std::vector<BuiltProfileFace> result;
    if (!selectedIndices.empty()) {
        const auto allProfiles = ClosedProfileFinder::findProfiles(sketch);
        for (int pidx : selectedIndices) {
            if (pidx < 0 || static_cast<size_t>(pidx) >= allProfiles.size()) continue;
            BuiltProfileFace bpf = SketchWireBuilder::buildFaceWithProvenance(
                sketch.plane(), allProfiles[static_cast<size_t>(pidx)]);
            if (!bpf.face.IsNull()) result.push_back(std::move(bpf));
        }
        if (result.empty()) {
            setErrMsg(errorOut, QStringLiteral("Selected contour indices produced no valid sketch faces"));
        }
        return result;
    }

    result = SketchWireBuilder::buildAllFacesWithProvenance(sketch);
    if (result.empty()) {
        TopoDS_Shape rawFace = sketch.toFace();
        if (!rawFace.IsNull() && rawFace.ShapeType() == TopAbs_FACE) {
            BuiltProfileFace fallback;
            fallback.face = TopoDS::Face(rawFace);
            result.push_back(std::move(fallback));
        }
    }
    if (result.empty()) {
        setErrMsg(errorOut, QStringLiteral("Failed to create face from sketch"));
    }
    return result;
}

} // namespace

CutExtrudeFeature::CutExtrudeFeature(int id)
    : SketchBasedFeature(id)
{
    m_name = QString("CutExtrude%1").arg(id);
}

CutExtrudeFeature::~CutExtrudeFeature() = default;

std::vector<int> CutExtrudeFeature::dependencies() const
{
    auto deps = SketchBasedFeature::dependencies();
    if (m_targetBody) deps.push_back(m_targetBody->id());
    return deps;
}

TopoDS_Shape CutExtrudeFeature::buildCutterShape(QString* errorOut) const
{
    if (!m_sketch) {
        setErrMsg(errorOut, QStringLiteral("No sketch assigned"));
        return TopoDS_Shape();
    }
    if (!std::isfinite(m_fromOffsetMm)) {
        setErrMsg(errorOut, QStringLiteral("From offset must be finite"));
        return TopoDS_Shape();
    }
    if (!isThroughAll()) {
        if (!std::isfinite(m_depth) || m_depth <= 1e-6) {
            setErrMsg(errorOut, QStringLiteral("Cut depth must be a finite value greater than 1e-6 mm"));
            return TopoDS_Shape();
        }
        if (m_directionMode == ExtrudeDirection::TwoSides && (!std::isfinite(m_depth2) || m_depth2 < 0.0)) {
            setErrMsg(errorOut, QStringLiteral("Second cut depth must be finite and non-negative"));
            return TopoDS_Shape();
        }
    }
    if (!m_sketch->isClosed()) {
        setErrMsg(errorOut, QStringLiteral("Sketch profile is not closed"));
        return TopoDS_Shape();
    }

    const auto builtProfs = collectSelectedProfiles(*m_sketch, m_selectedProfileIndices, errorOut);
    if (builtProfs.empty()) return TopoDS_Shape();

    const auto& plane = m_sketch->plane();
    gp_Vec unitDir(plane.normal().x(), plane.normal().y(), plane.normal().z());
    const double mag = unitDir.Magnitude();
    if (!std::isfinite(mag) || mag <= 1e-9) {
        setErrMsg(errorOut, QStringLiteral("Sketch plane normal is degenerate"));
        return TopoDS_Shape();
    }
    unitDir.Normalize();
    if (m_flipDirection) unitDir.Reverse();

    const TopoDS_Shape targetShape = (m_targetBody && m_targetBody->hasShape()) ? m_targetBody->shape() : TopoDS_Shape();
    const double span = computeTargetSpan(targetShape, plane);
    const CutInterval iv = computeCutInterval(
        m_endCondition, m_directionMode, m_fromOffsetMm, m_depth, m_depth2, span);
    const double len = iv.zEnd - iv.zStart;
    if (!std::isfinite(len) || len <= 1e-6) {
        setErrMsg(errorOut, QStringLiteral("Cut extrusion span must be positive"));
        return TopoDS_Shape();
    }

    try {
        gp_Trsf shift;
        const bool needShift = std::abs(iv.zStart) > 1e-9;
        if (needShift) shift.SetTranslation(unitDir * iv.zStart);

        BRep_Builder builder;
        TopoDS_Compound cutterComp;
        builder.MakeCompound(cutterComp);
        TopoDS_Shape singlePrism;
        int prismCount = 0;

        for (const auto& bpf : builtProfs) {
            TopoDS_Shape startFace = bpf.face;
            if (needShift) {
                BRepBuilderAPI_Transform xform(bpf.face, shift, Standard_True);
                if (!xform.IsDone()) {
                    setErrMsg(errorOut, QStringLiteral("Failed to position sketch profile for cut"));
                    return TopoDS_Shape();
                }
                startFace = xform.Shape();
            }
            BRepPrimAPI_MakePrism prism(startFace, unitDir * len, Standard_False);
            if (!prism.IsDone()) {
                setErrMsg(errorOut, QStringLiteral("Failed to create prism for cut"));
                return TopoDS_Shape();
            }
            singlePrism = prism.Shape();
            builder.Add(cutterComp, singlePrism);
            ++prismCount;
        }
        const TopoDS_Shape profileCutter = (prismCount == 1) ? singlePrism : TopoDS_Shape(cutterComp);
        if (!m_flipSideToCut || targetShape.IsNull()) {
            return profileCutter;
        }

        const TopoDS_Shape slabBox = buildTargetSlabBox(targetShape, plane, unitDir, iv);
        if (slabBox.IsNull()) {
            setErrMsg(errorOut, QStringLiteral("Failed to construct enclosing slab for Flip Side to Cut"));
            return TopoDS_Shape();
        }
        BRepAlgoAPI_Cut outerCut(slabBox, profileCutter);
        outerCut.SetFuzzyValue(1e-4);
        outerCut.SetRunParallel(Standard_True);
        outerCut.Build();
        if (!outerCut.IsDone() || outerCut.Shape().IsNull()) {
            setErrMsg(errorOut, QStringLiteral("Failed to construct outer cutter for Flip Side to Cut"));
            return TopoDS_Shape();
        }
        return outerCut.Shape();
    } catch (const Standard_Failure& e) {
        setErrMsg(errorOut, QString("OCCT error: %1").arg(e.GetMessageString()));
        return TopoDS_Shape();
    }
}

bool CutExtrudeFeature::recompute()
{
    clearError();
    m_shape = TopoDS_Shape();
    m_shapeHistory.clear();

    if (!m_sketch) { setError("No sketch assigned"); m_isDirty = false; return false; }
    if (!m_targetBody) { setError("No target body assigned"); m_isDirty = false; return false; }
    if (!m_targetBody->hasShape()) { setError("Target body has no shape"); m_isDirty = false; return false; }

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

    QString cutterErr;
    const TopoDS_Shape toolShape = buildCutterShape(&cutterErr);
    if (toolShape.IsNull()) {
        setError(cutterErr.isEmpty() ? QStringLiteral("Failed to build cut tool geometry") : cutterErr);
        m_isDirty = false;
        return false;
    }

    try {
        BRepAlgoAPI_Cut cut(m_targetBody->shape(), toolShape);
        cut.SetFuzzyValue(1e-4);
        cut.SetRunParallel(Standard_True);
        cut.Build();
        if (!cut.IsDone()) {
            setError("Boolean cut operation failed");
            m_isDirty = false;
            return false;
        }

        const TopoDS_Shape result = cut.Shape();
        if (!hasValidSolid(result)) {
            setError("Boolean cut produced an invalid or empty B-Rep solid");
            m_isDirty = false;
            return false;
        }

        GProp_GProps origProps, cutProps;
        BRepGProp::VolumeProperties(m_targetBody->shape(), origProps);
        BRepGProp::VolumeProperties(result, cutProps);
        const double origVol = std::abs(origProps.Mass());
        const double cutVol = std::abs(cutProps.Mass());
        if (!std::isfinite(origVol) || !std::isfinite(cutVol) || (origVol - cutVol) <= 1e-6) {
            setError("Cut tool does not intersect target body");
            m_isDirty = false;
            return false;
        }

        m_shapeHistory.propagateFromParent(
            m_targetBody->shape(), m_targetBody->shapeHistory(), cut.History(), result);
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

void CutExtrudeFeature::setTargetBody(IFeature* body)
{
    if (m_targetBody != body) { m_targetBody = body; m_isDirty = true; }
}

void CutExtrudeFeature::setDepth(double depth)
{
    if (m_depth != depth) { m_depth = depth; m_isDirty = true; }
}

void CutExtrudeFeature::setDepth2(double depth2)
{
    if (m_depth2 != depth2) { m_depth2 = depth2; m_isDirty = true; }
}

void CutExtrudeFeature::setDirectionMode(ExtrudeDirection mode)
{
    if (m_directionMode != mode) { m_directionMode = mode; m_isDirty = true; }
}

void CutExtrudeFeature::setEndCondition(CutEndCondition cond)
{
    if (m_endCondition != cond) { m_endCondition = cond; m_isDirty = true; }
}

void CutExtrudeFeature::setThroughAll(bool throughAll)
{
    const CutEndCondition next = throughAll ? CutEndCondition::ThroughAllBoth : CutEndCondition::Blind;
    if (m_endCondition != next) { m_endCondition = next; m_isDirty = true; }
}

void CutExtrudeFeature::setFlipDirection(bool flip)
{
    if (m_flipDirection != flip) { m_flipDirection = flip; m_isDirty = true; }
}

void CutExtrudeFeature::setFromOffset(double offsetMm)
{
    if (m_fromOffsetMm != offsetMm) { m_fromOffsetMm = offsetMm; m_isDirty = true; }
}

void CutExtrudeFeature::setSelectedProfileIndices(const std::vector<int>& indices)
{
    if (m_selectedProfileIndices != indices) { m_selectedProfileIndices = indices; m_isDirty = true; }
}

void CutExtrudeFeature::setFlipSideToCut(bool flipSide)
{
    if (m_flipSideToCut != flipSide) { m_flipSideToCut = flipSide; m_isDirty = true; }
}

} // namespace TubeCAD::Model
