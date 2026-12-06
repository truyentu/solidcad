// libs/TubeCAD.Model/src/Features/ShellFeature.cpp
#include <TubeCAD/Model/Features/ShellFeature.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepOffsetAPI_MakeOffsetShape.hxx>
#include <BRepOffsetAPI_MakeThickSolid.hxx>
#include <BRepTools_History.hxx>
#include <TopoDS_Shell.hxx>
#include <BRepOffset_Mode.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_JoinType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>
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

int pickDefaultOpenFaceIndex(const std::vector<TopoDS_Face>& faces)
{
    int topZIdx = -1;
    double bestTopZ = -std::numeric_limits<double>::infinity();
    int largestPlanarIdx = -1;
    double largestPlanarArea = -1.0;
    int largestAnyIdx = -1;
    double largestAnyArea = -1.0;

    for (size_t i = 0; i < faces.size(); ++i) {
        GProp_GProps fProps;
        BRepGProp::SurfaceProperties(faces[i], fProps);
        const double area = std::abs(fProps.Mass());
        if (area > largestAnyArea) {
            largestAnyArea = area;
            largestAnyIdx = static_cast<int>(i);
        }

        BRepAdaptor_Surface surf(faces[i]);
        if (surf.GetType() != GeomAbs_Plane) continue;
        if (area > largestPlanarArea) {
            largestPlanarArea = area;
            largestPlanarIdx = static_cast<int>(i);
        }
        gp_Dir n = surf.Plane().Axis().Direction();
        if (faces[i].Orientation() == TopAbs_REVERSED) n.Reverse();
        if (n.Z() > 0.9) {
            const double cz = fProps.CentreOfMass().Z();
            if (cz > bestTopZ) {
                bestTopZ = cz;
                topZIdx = static_cast<int>(i);
            }
        }
    }

    if (topZIdx >= 0) return topZIdx;
    if (largestPlanarIdx >= 0) return largestPlanarIdx;
    return largestAnyIdx;
}

bool runThickSolid(const TopoDS_Shape& baseCopy,
                   const TopTools_ListOfShape& facesToRemove,
                   double signedThickness,
                   GeomAbs_JoinType joinType,
                   TopoDS_Shape& outShape,
                   Handle(BRepTools_History)& outHist)
{
    outHist.Nullify();
    try {
        BRepOffsetAPI_MakeThickSolid maker;
        maker.MakeThickSolidByJoin(baseCopy, facesToRemove, signedThickness, 1e-3,
                                   BRepOffset_Skin, Standard_False, Standard_False, joinType);
        if (!maker.IsDone() || maker.Shape().IsNull()) return false;
        const TopoDS_Shape cand = maker.Shape();
        if (!isValidSolidShape(cand)) return false;
        outShape = cand;
        try {
            TopTools_ListOfShape args;
            args.Append(baseCopy);
            outHist = new BRepTools_History(args, maker);
        } catch (const Standard_Failure&) {
            outHist.Nullify();
        }
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

int findFaceExplorerIdx(const TopoDS_Shape& shape, const TopoDS_Face& target)
{
    int idx = 0;
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next(), ++idx) {
        if (exp.Current().IsSame(target)) return idx;
    }
    return -1;
}

} // namespace

ShellFeature::ShellFeature(int id)
    : m_id(id)
    , m_name(QStringLiteral("Shell%1").arg(id))
{
}

ShellFeature::~ShellFeature() = default;

std::vector<int> ShellFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_targetBody) deps.push_back(m_targetBody->id());
    return deps;
}

bool ShellFeature::isValid() const
{
    return !m_shape.IsNull() && m_errorMessage.isEmpty();
}

void ShellFeature::setTargetBody(IFeature* targetBody)
{
    if (m_targetBody != targetBody) { m_targetBody = targetBody; m_isDirty = true; }
}

void ShellFeature::setWallThicknessMm(double thicknessMm)
{
    if (m_wallThicknessMm != thicknessMm) { m_wallThicknessMm = thicknessMm; m_isDirty = true; }
}

void ShellFeature::setOpenFaceIndices(const std::vector<int>& indices)
{
    if (m_openFaceIndices != indices || !m_openFaceRefs.empty()) {
        m_openFaceIndices = indices;
        m_openFaceRefs.clear();
        m_isDirty = true;
    }
}

void ShellFeature::setOpenFaceRefs(const std::vector<TopoRef>& refs)
{
    m_openFaceRefs = refs;
    m_isDirty = true;
}

void ShellFeature::setOutward(bool outward)
{
    if (m_outward != outward) { m_outward = outward; m_isDirty = true; }
}

void ShellFeature::setHollowCavity(bool hollow)
{
    if (m_hollowCavity != hollow) { m_hollowCavity = hollow; m_isDirty = true; }
}

bool ShellFeature::recompute()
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
        return fail(QStringLiteral("Shell requires a valid target body with shape"));
    }
    if (!std::isfinite(m_wallThicknessMm) || m_wallThicknessMm <= 1e-4) {
        return fail(QStringLiteral("Shell wallThicknessMm must be finite and greater than 1e-4 mm"));
    }

    try {
        const TopoDS_Shape& parentShape = m_targetBody->shape();
        const FeatureShapeHistory* parentHist = m_targetBody->shapeHistory();

        BRepBuilderAPI_Copy copyMaker(parentShape, Standard_True);
        if (!copyMaker.IsDone() || copyMaker.Shape().IsNull()) {
            return fail(QStringLiteral("Failed to copy target body for Shell"));
        }
        const TopoDS_Shape baseCopy = copyMaker.Shape();
        const double volBefore = signedVolume(baseCopy);
        if (volBefore <= 1e-6) {
            return fail(QStringLiteral("Target body has non-positive volume"));
        }

        FeatureShapeHistory baseCopyHist;
        baseCopyHist.propagateAcrossCopy(parentShape, parentHist, baseCopy);

        std::vector<TopoDS_Face> parentFaces;
        for (TopExp_Explorer exp(parentShape, TopAbs_FACE); exp.More(); exp.Next()) {
            parentFaces.push_back(TopoDS::Face(exp.Current()));
        }
        std::vector<TopoDS_Face> allFaces;
        for (TopExp_Explorer exp(baseCopy, TopAbs_FACE); exp.More(); exp.Next()) {
            allFaces.push_back(TopoDS::Face(exp.Current()));
        }
        if (allFaces.empty()) {
            return fail(QStringLiteral("Target body has no faces to shell"));
        }

        if (m_hollowCavity) {
            const double innerOffset = -m_wallThicknessMm;
            BRepOffsetAPI_MakeOffsetShape offMaker;
            offMaker.PerformByJoin(baseCopy, innerOffset, 1e-3, BRepOffset_Skin,
                                   Standard_False, Standard_False, GeomAbs_Intersection);
            if (!offMaker.IsDone() || offMaker.Shape().IsNull()) {
                return fail(QStringLiteral("Hollow cavity offset failed at wall thickness %1 mm").arg(m_wallThicknessMm));
            }
            TopoDS_Shape coreSolid = offMaker.Shape();
            if (!TopExp_Explorer(coreSolid, TopAbs_SOLID).More()) {
                BRepBuilderAPI_MakeSolid mkSol;
                for (TopExp_Explorer shExp(coreSolid, TopAbs_SHELL); shExp.More(); shExp.Next()) {
                    mkSol.Add(TopoDS::Shell(shExp.Current()));
                }
                if (mkSol.IsDone()) coreSolid = mkSol.Shape();
            }
            BRepAlgoAPI_Cut hollowCut(baseCopy, coreSolid);
            hollowCut.SetFuzzyValue(1e-4);
            hollowCut.Build();
            if (!hollowCut.IsDone() || !isValidSolidShape(hollowCut.Shape())) {
                return fail(QStringLiteral("Hollow cavity boolean cut failed"));
            }
            const double volHollow = signedVolume(hollowCut.Shape());
            if (!(volHollow > 1e-6 && volHollow < volBefore - 1e-4)) {
                return fail(QStringLiteral("Hollow cavity did not reduce interior volume"));
            }
            m_shapeHistory.propagateFromParent(
                baseCopy, &baseCopyHist, hollowCut.History(), hollowCut.Shape(), m_id, TopoRole::ShellInnerWall);
            m_shape = hollowCut.Shape();
            m_isDirty = false;
            return true;
        }

        TopTools_ListOfShape facesToRemove;
        std::vector<SemanticFaceKey> explicitlyRemovedKeys;
        if (!m_openFaceRefs.empty()) {
            std::vector<int> syncedIndices;
            std::unordered_set<int> added;
            for (const auto& ref : m_openFaceRefs) {
                const auto res = TopoRefResolver::resolveFace(
                    ref, parentShape, m_targetBody->id(), parentHist);
                if (!res.isValid()) {
                    ++m_unresolvedFaceRefCount;
                    m_lastResolveState = res.state;
                    const QString prefix = (res.state == TopoRefState::Ambiguous)
                        ? QStringLiteral("WARN_AMBIGUOUS_TOPOREF")
                        : QStringLiteral("WARN_MISSING_TOPOREF");
                    const QString msg = res.diagnostic.startsWith(QLatin1String("WARN_"))
                        ? res.diagnostic
                        : QStringLiteral("%1: %2").arg(prefix, res.diagnostic);
                    return fail(msg);
                }
                const TopoDS_Face origFace = TopoDS::Face(res.shape);
                SemanticFaceKey rk;
                if (parentHist && parentHist->findFaceKey(origFace, rk)) {
                    explicitlyRemovedKeys.push_back(rk);
                }
                const int expIdx = findFaceExplorerIdx(parentShape, origFace);
                if (expIdx >= 0 && expIdx < static_cast<int>(allFaces.size()) && added.insert(expIdx).second) {
                    syncedIndices.push_back(expIdx);
                    facesToRemove.Append(allFaces[static_cast<size_t>(expIdx)]);
                }
            }
            if (static_cast<int>(added.size()) >= static_cast<int>(allFaces.size())) {
                return fail(QStringLiteral("Shell cannot remove all faces of target body"));
            }
            if (!syncedIndices.empty()) {
                m_openFaceIndices = syncedIndices;
            }
        } else if (!m_openFaceIndices.empty()) {
            std::unordered_set<int> added;
            std::vector<TopoRef> autoCaptured;
            for (int idx : m_openFaceIndices) {
                if (idx < 0 || idx >= static_cast<int>(allFaces.size())) {
                    return fail(QStringLiteral("Shell open face index %1 out of range (face count: %2)")
                        .arg(idx).arg(allFaces.size()));
                }
                if (added.insert(idx).second) {
                    facesToRemove.Append(allFaces[static_cast<size_t>(idx)]);
                    if (idx < static_cast<int>(parentFaces.size())) {
                        const TopoDS_Face& pf = parentFaces[static_cast<size_t>(idx)];
                        SemanticFaceKey rk;
                        if (parentHist && parentHist->findFaceKey(pf, rk)) {
                            explicitlyRemovedKeys.push_back(rk);
                        }
                        autoCaptured.push_back(TopoRefResolver::captureFaceRef(
                            0, m_targetBody->id(), TopoRole::GenericFace, -1, pf, parentShape, parentHist));
                    }
                }
            }
            if (static_cast<int>(added.size()) >= static_cast<int>(allFaces.size())) {
                return fail(QStringLiteral("Shell cannot remove all faces of target body"));
            }
            if (!autoCaptured.empty()) {
                m_openFaceRefs = std::move(autoCaptured);
            }
        } else {
            const int autoIdx = pickDefaultOpenFaceIndex(allFaces);
            if (autoIdx < 0) {
                return fail(QStringLiteral("Shell failed to select an open face"));
            }
            facesToRemove.Append(allFaces[static_cast<size_t>(autoIdx)]);
            if (autoIdx < static_cast<int>(parentFaces.size())) {
                SemanticFaceKey rk;
                if (parentHist && parentHist->findFaceKey(parentFaces[static_cast<size_t>(autoIdx)], rk)) {
                    explicitlyRemovedKeys.push_back(rk);
                }
            }
        }

        const double signedThick = m_outward ? m_wallThicknessMm : -m_wallThicknessMm;
        TopoDS_Shape candidate;
        Handle(BRepTools_History) thickHist;
        if (!runThickSolid(baseCopy, facesToRemove, signedThick, GeomAbs_Intersection, candidate, thickHist)) {
            if (!runThickSolid(baseCopy, facesToRemove, signedThick, GeomAbs_Arc, candidate, thickHist)) {
                return fail(QStringLiteral("OCCT MakeThickSolidByJoin failed at wall thickness %1 mm")
                    .arg(m_wallThicknessMm));
            }
        }

        const double volAfter = signedVolume(candidate);
        if (m_outward) {
            if (!(volAfter > volBefore + 1e-4)) {
                return fail(QStringLiteral("Outward Shell did not increase solid volume"));
            }
        } else {
            if (!(volAfter > 1e-6 && volAfter < volBefore - 1e-4)) {
                return fail(QStringLiteral("Inward Shell did not produce a valid hollow volume"));
            }
        }

        m_shapeHistory.propagateFromParent(
            baseCopy, &baseCopyHist, thickHist, candidate, m_id, TopoRole::ShellInnerWall);
        for (const auto& rk : explicitlyRemovedKeys) {
            m_shapeHistory.markFaceKeyRemoved(rk);
        }
        m_shape = candidate;
    } catch (const Standard_Failure& ex) {
        return fail(QStringLiteral("OCCT Shell error: %1").arg(ex.GetMessageString()));
    }

    m_isDirty = false;
    return true;
}

} // namespace TubeCAD::Model
