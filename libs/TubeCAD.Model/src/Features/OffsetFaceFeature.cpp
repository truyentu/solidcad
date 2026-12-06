// libs/TubeCAD.Model/src/Features/OffsetFaceFeature.cpp
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceCylinderOps.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepOffset_MakeOffset.hxx>
#include <BRepOffset_Mode.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepTools_History.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_JoinType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include <cmath>
#include <vector>

namespace TubeCAD::Model {

namespace {

double signedVolume(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const double v = props.Mass();
    return std::isfinite(v) ? v : 0.0;
}

bool isValidSolidShape(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return false;
    TopExp_Explorer exp(shape, TopAbs_SOLID);
    if (!exp.More()) return false;
    return BRepCheck_Analyzer(shape).IsValid() == Standard_True && signedVolume(shape) > 1e-6;
}

bool computeFaceOutwardNormal(const TopoDS_Face& face, gp_Dir& outNormal)
{
    BRepAdaptor_Surface surf(face);
    if (surf.GetType() != GeomAbs_Plane) return false;
    gp_Dir n = surf.Plane().Axis().Direction();
    if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
    outNormal = n;
    return true;
}

TopoDS_Shape tryUnifySolid(const TopoDS_Shape& shape, Handle(BRepTools_History)& outHist)
{
    outHist.Nullify();
    try {
        ShapeUpgrade_UnifySameDomain unifier(shape, Standard_True, Standard_True, Standard_False);
        unifier.Build();
        const TopoDS_Shape unified = unifier.Shape();
        if (isValidSolidShape(unified)) {
            outHist = unifier.History();
            return unified;
        }
    } catch (const Standard_Failure&) {
    }
    return shape;
}

int findFaceExplorerIndex(const TopoDS_Shape& shape, const TopoDS_Face& target)
{
    int idx = 0;
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next(), ++idx) {
        if (exp.Current().IsSame(target)) return idx;
    }
    return -1;
}

} // namespace

OffsetFaceFeature::OffsetFaceFeature(int id)
    : m_id(id)
    , m_name(QStringLiteral("OffsetFace%1").arg(id))
{
}

OffsetFaceFeature::~OffsetFaceFeature() = default;

std::vector<int> OffsetFaceFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_targetBody) deps.push_back(m_targetBody->id());
    return deps;
}

bool OffsetFaceFeature::isValid() const
{
    return !m_shape.IsNull() && m_errorMessage.isEmpty();
}

void OffsetFaceFeature::setTargetBody(IFeature* targetBody)
{
    if (m_targetBody != targetBody) { m_targetBody = targetBody; m_isDirty = true; }
}

void OffsetFaceFeature::setFaceIndex(int faceIndex)
{
    if (m_faceIndex != faceIndex || m_faceRef.isValidRef()) {
        m_faceIndex = faceIndex;
        m_faceRef = TopoRef{};
        m_isDirty = true;
    }
}

void OffsetFaceFeature::setFaceRef(const TopoRef& ref)
{
    m_faceRef = ref;
    m_isDirty = true;
}

void OffsetFaceFeature::setExtraFaceRefs(const std::vector<TopoRef>& refs)
{
    m_extraFaceRefs = refs;
    m_isDirty = true;
}

void OffsetFaceFeature::setOffsetMm(double offsetMm)
{
    if (m_offsetMm != offsetMm) { m_offsetMm = offsetMm; m_isDirty = true; }
}

int OffsetFaceFeature::findFaceIndexByNormal(const TopoDS_Shape& shape,
                                             double nx, double ny, double nz,
                                             double minDot)
{
    if (shape.IsNull()) return -1;
    const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (!std::isfinite(len) || len <= 1e-9) return -1;
    const gp_Dir targetDir(nx / len, ny / len, nz / len);

    int bestIdx = -1;
    double bestDot = minDot;
    int idx = 0;
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next(), ++idx) {
        gp_Dir n;
        if (!computeFaceOutwardNormal(TopoDS::Face(exp.Current()), n)) continue;
        const double d = n.Dot(targetDir);
        if (d >= bestDot) {
            bestDot = d;
            bestIdx = idx;
        }
    }
    return bestIdx;
}

bool OffsetFaceFeature::recompute()
{
    m_errorMessage.clear();
    m_shape = TopoDS_Shape();
    m_shapeHistory.clear();
    m_unresolvedFaceRefCount = 0;
    m_lastResolveState = TopoRefState::Valid;

    auto fail = [this](const QString& msg) {
        m_shape = TopoDS_Shape();
        m_errorMessage = msg;
        m_isDirty = false;
        return false;
    };

    if (!m_targetBody || !m_targetBody->hasShape()) {
        return fail(QStringLiteral("OffsetFace requires a valid target body with shape"));
    }
    if (!std::isfinite(m_offsetMm) || std::abs(m_offsetMm) <= 1e-6) {
        return fail(QStringLiteral("OffsetFace offsetMm must be finite and non-zero"));
    }
    if (!m_faceRef.isValidRef() && m_faceIndex < 0) {
        return fail(QStringLiteral("OffsetFace faceIndex must be non-negative"));
    }

    try {
        const TopoDS_Shape& parentShape = m_targetBody->shape();
        const FeatureShapeHistory* parentHist = m_targetBody->shapeHistory();

        TopoDS_Face origFace;
        if (m_faceRef.isValidRef()) {
            const auto res = TopoRefResolver::resolveFace(
                m_faceRef, parentShape, m_targetBody->id(), parentHist);
            m_lastResolveState = res.state;
            if (!res.isValid()) {
                m_unresolvedFaceRefCount = 1;
                const QString prefix = (res.state == TopoRefState::Ambiguous)
                    ? QStringLiteral("WARN_AMBIGUOUS_TOPOREF")
                    : QStringLiteral("WARN_MISSING_TOPOREF");
                const QString msg = res.diagnostic.startsWith(QLatin1String("WARN_"))
                    ? res.diagnostic
                    : QStringLiteral("%1: %2").arg(prefix, res.diagnostic);
                return fail(msg);
            }
            origFace = TopoDS::Face(res.shape);
            const int resolvedIdx = findFaceExplorerIndex(parentShape, origFace);
            if (resolvedIdx >= 0) m_faceIndex = resolvedIdx;
        } else {
            int idx = 0;
            for (TopExp_Explorer exp(parentShape, TopAbs_FACE); exp.More(); exp.Next(), ++idx) {
                if (idx == m_faceIndex) {
                    origFace = TopoDS::Face(exp.Current());
                    break;
                }
            }
            if (origFace.IsNull()) {
                return fail(QStringLiteral("OffsetFace faceIndex %1 out of range (face count: %2)")
                    .arg(m_faceIndex).arg(idx));
            }
            m_faceRef = TopoRefResolver::captureFaceRef(
                0, m_targetBody->id(), TopoRole::GenericFace, -1, origFace, parentShape, parentHist);
        }

        BRepBuilderAPI_Copy copyMaker(parentShape, Standard_True);
        if (!copyMaker.IsDone() || copyMaker.Shape().IsNull()) {
            return fail(QStringLiteral("Failed to copy target body for OffsetFace"));
        }
        const TopoDS_Shape baseCopy = copyMaker.Shape();
        const double volBefore = signedVolume(baseCopy);
        if (volBefore <= 1e-6) {
            return fail(QStringLiteral("Target body has non-positive volume"));
        }

        FeatureShapeHistory baseCopyHist;
        baseCopyHist.propagateAcrossCopy(parentShape, parentHist, baseCopy);

        SemanticFaceKey shiftedKey{m_id, TopoRole::OffsetFace, -1, -1};
        if (parentHist) {
            parentHist->findFaceKey(origFace, shiftedKey);
        }

        TopoDS_Face targetFace;
        int copyIdx = 0;
        for (TopExp_Explorer exp(baseCopy, TopAbs_FACE); exp.More(); exp.Next(), ++copyIdx) {
            if (copyIdx == m_faceIndex) {
                targetFace = TopoDS::Face(exp.Current());
                break;
            }
        }
        if (targetFace.IsNull()) {
            return fail(QStringLiteral("OffsetFace failed to map target face onto working copy"));
        }

        auto applySingleFaceOffset = [&](const TopoDS_Shape& curShape,
                                         const FeatureShapeHistory& curHist,
                                         const TopoDS_Face& targetFace,
                                         const SemanticFaceKey& shiftedKey,
                                         TopoDS_Shape& nextShape,
                                         FeatureShapeHistory& nextHist,
                                         QString& stepErr) -> bool {
            gp_Dir outwardNormal;
            if (computeFaceOutwardNormal(targetFace, outwardNormal)) {
                if (m_offsetMm > 0.0) {
                    const gp_Vec extVec = gp_Vec(outwardNormal) * m_offsetMm;
                    BRepPrimAPI_MakePrism prism(targetFace, extVec, Standard_True);
                    if (!prism.IsDone() || prism.Shape().IsNull()) { stepErr = QStringLiteral("OffsetFace failed to build outward push prism"); return false; }
                    FeatureShapeHistory prismHist;
                    prismHist.recordCreatorFeature(shiftedKey.creatorFeatureId);
                    for (TopExp_Explorer exp(prism.LastShape(), TopAbs_FACE); exp.More(); exp.Next()) {
                        prismHist.setFaceKey(TopoDS::Face(exp.Current()), shiftedKey);
                    }
                    BRepAlgoAPI_Fuse fuse;
                    TopTools_ListOfShape args; args.Append(curShape);
                    TopTools_ListOfShape tools; tools.Append(prism.Shape());
                    fuse.SetArguments(args); fuse.SetTools(tools);
                    fuse.SetFuzzyValue(1e-4); fuse.SetNonDestructive(Standard_True);
                    fuse.Build();
                    if (!fuse.IsDone() || fuse.HasErrors() || fuse.Shape().IsNull()) { stepErr = QStringLiteral("OffsetFace outward Boolean fuse failed"); return false; }
                    const TopoDS_Shape fused = fuse.Shape();
                    FeatureShapeHistory fusedHist;
                    fusedHist.propagateFromParent(curShape, &curHist, fuse.History(), fused);
                    fusedHist.mergeToolProvenance(prism.Shape(), prismHist, fuse.History(), fused);
                    Handle(BRepTools_History) uniHist;
                    nextShape = tryUnifySolid(fused, uniHist);
                    if (!uniHist.IsNull()) nextHist.propagateFromParent(fused, &fusedHist, uniHist, nextShape, m_id, TopoRole::OffsetFace);
                    else nextHist = fusedHist;
                    return true;
                }
                const double depth = -m_offsetMm;
                constexpr double kOvershoot = 0.5;
                gp_Trsf shift; shift.SetTranslation(gp_Vec(outwardNormal) * kOvershoot);
                BRepBuilderAPI_Transform moveFace(targetFace, shift, Standard_True);
                if (!moveFace.IsDone() || moveFace.Shape().IsNull()) { stepErr = QStringLiteral("OffsetFace failed to shift planar cutter face"); return false; }
                const gp_Vec cutVec = gp_Vec(outwardNormal) * (-(depth + kOvershoot));
                BRepPrimAPI_MakePrism prism(moveFace.Shape(), cutVec, Standard_True);
                if (!prism.IsDone() || prism.Shape().IsNull()) { stepErr = QStringLiteral("OffsetFace failed to build inward pull cutter"); return false; }
                FeatureShapeHistory prismHist;
                prismHist.recordCreatorFeature(shiftedKey.creatorFeatureId);
                for (TopExp_Explorer exp(prism.LastShape(), TopAbs_FACE); exp.More(); exp.Next()) {
                    prismHist.setFaceKey(TopoDS::Face(exp.Current()), shiftedKey);
                }
                BRepAlgoAPI_Cut cut;
                TopTools_ListOfShape args; args.Append(curShape);
                TopTools_ListOfShape tools; tools.Append(prism.Shape());
                cut.SetArguments(args); cut.SetTools(tools);
                cut.SetFuzzyValue(1e-4); cut.SetNonDestructive(Standard_True);
                cut.Build();
                if (!cut.IsDone() || cut.HasErrors() || cut.Shape().IsNull()) { stepErr = QStringLiteral("OffsetFace inward Boolean cut failed"); return false; }
                const TopoDS_Shape cutRes = cut.Shape();
                FeatureShapeHistory cutHist;
                cutHist.propagateFromParent(curShape, &curHist, cut.History(), cutRes);
                cutHist.mergeToolProvenance(prism.Shape(), prismHist, cut.History(), cutRes);
                Handle(BRepTools_History) uniHist;
                nextShape = tryUnifySolid(cutRes, uniHist);
                if (!uniHist.IsNull()) nextHist.propagateFromParent(cutRes, &cutHist, uniHist, nextShape, m_id, TopoRole::OffsetFace);
                else nextHist = cutHist;
                return true;
            }

            // B3-04d: Exact analytical cylindrical radial offset (internal holes & external bosses!)
            CylinderFaceInfo cylInfo;
            if (OffsetFaceCylinderOps::inspectCylindricalFace(targetFace, cylInfo)) {
                Handle(BRepTools_History) cylHist;
                if (!OffsetFaceCylinderOps::applyCylindricalRadialOffset(curShape, targetFace, m_offsetMm, nextShape, cylHist, stepErr)) {
                    return false;
                }
                nextHist.propagateFromParent(curShape, &curHist, cylHist, nextShape, m_id, TopoRole::OffsetFace);
                return true;
            }

            BRepOffset_MakeOffset offsetter;
            offsetter.Initialize(curShape, 0.0, 1e-3, BRepOffset_Skin, Standard_False, Standard_False, GeomAbs_Arc);
            offsetter.SetOffsetOnFace(targetFace, m_offsetMm);
            offsetter.MakeOffsetShape();
            if (!offsetter.IsDone() || offsetter.Shape().IsNull()) {
                stepErr = QStringLiteral("OffsetFace curved surface offset failed");
                return false;
            }
            nextShape = offsetter.Shape();
            nextHist.propagateFromParent(curShape, &curHist, nullptr, nextShape, m_id, TopoRole::OffsetFace);
            return true;
        };

        TopoDS_Shape candidate;
        FeatureShapeHistory outHist;
        QString stepErr;
        if (!applySingleFaceOffset(baseCopy, baseCopyHist, targetFace, shiftedKey, candidate, outHist, stepErr)) {
            return fail(stepErr);
        }

        // B3-04d Multi-Face Offset: apply sequentially to any extra selected faces
        for (const auto& extraRef : m_extraFaceRefs) {
            if (!extraRef.isValidRef()) continue;
            const auto exRes = TopoRefResolver::resolveFace(extraRef, candidate, m_targetBody->id(), &outHist);
            if (!exRes.isValid()) {
                ++m_unresolvedFaceRefCount;
                continue;
            }
            const TopoDS_Face exFace = TopoDS::Face(exRes.shape);
            SemanticFaceKey exKey{m_id, TopoRole::OffsetFace, -1, -1};
            outHist.findFaceKey(exFace, exKey);
            TopoDS_Shape nextCand;
            FeatureShapeHistory nextH;
            if (!applySingleFaceOffset(candidate, outHist, exFace, exKey, nextCand, nextH, stepErr)) {
                return fail(stepErr);
            }
            candidate = nextCand;
            outHist = std::move(nextH);
        }

        if (!isValidSolidShape(candidate)) {
            return fail(QStringLiteral("OffsetFace produced an invalid B-Rep solid"));
        }
        const double volAfter = signedVolume(candidate);
        if (m_offsetMm > 0.0 && !(volAfter > volBefore + 1e-4)) {
            return fail(QStringLiteral("OffsetFace push did not increase solid volume"));
        }
        if (m_offsetMm < 0.0 && !(volAfter < volBefore - 1e-4)) {
            return fail(QStringLiteral("OffsetFace pull did not decrease solid volume"));
        }

        m_shapeHistory = std::move(outHist);
        m_shape = candidate;
    } catch (const Standard_Failure& ex) {
        return fail(QStringLiteral("OCCT OffsetFace error: %1").arg(ex.GetMessageString()));
    }

    m_isDirty = false;
    return true;
}

} // namespace TubeCAD::Model
