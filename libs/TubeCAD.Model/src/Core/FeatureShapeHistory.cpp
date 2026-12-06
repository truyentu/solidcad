// libs/TubeCAD.Model/src/Core/FeatureShapeHistory.cpp
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListIteratorOfListOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model {

namespace {

TopoDS_Shape canonicalFaceKeyShape(const TopoDS_Face& face)
{
    return face.IsNull() ? TopoDS_Shape() : face.Oriented(TopAbs_FORWARD);
}

void mergeIntoCumulative(Handle(BRepTools_History)& cum, const Handle(BRepTools_History)& step)
{
    if (step.IsNull()) return;
    if (cum.IsNull()) {
        cum = new BRepTools_History();
    }
    cum->Merge(step);
}

} // namespace

void FeatureShapeHistory::clear()
{
    m_stepHistory.Nullify();
    m_cumulativeHistory.Nullify();
    m_faceKeys.Clear();
    m_recordedCreatorIds.clear();
    m_removedFaceKeys.clear();
}

void FeatureShapeHistory::recordCreatorFeature(int featureId)
{
    if (featureId >= 0) m_recordedCreatorIds.insert(featureId);
}

bool FeatureShapeHistory::hasCreatorProvenance(int creatorFeatureId) const noexcept
{
    return creatorFeatureId >= 0 &&
           m_recordedCreatorIds.find(creatorFeatureId) != m_recordedCreatorIds.end();
}

void FeatureShapeHistory::setFaceKey(const TopoDS_Face& face, const SemanticFaceKey& key)
{
    if (face.IsNull() || key.creatorFeatureId < 0) return;
    m_faceKeys.Bind(canonicalFaceKeyShape(face), key);
    m_removedFaceKeys.erase(
        std::remove(m_removedFaceKeys.begin(), m_removedFaceKeys.end(), key),
        m_removedFaceKeys.end());
}

bool FeatureShapeHistory::findFaceKey(const TopoDS_Face& face, SemanticFaceKey& outKey) const
{
    if (face.IsNull()) return false;
    const TopoDS_Shape k = canonicalFaceKeyShape(face);
    if (!m_faceKeys.IsBound(k)) return false;
    outKey = m_faceKeys.Find(k);
    return true;
}

void FeatureShapeHistory::markFaceKeyRemoved(const SemanticFaceKey& key)
{
    if (!key.isMeaningful()) return;
    if (std::find(m_removedFaceKeys.begin(), m_removedFaceKeys.end(), key) == m_removedFaceKeys.end()) {
        m_removedFaceKeys.push_back(key);
    }
}

bool FeatureShapeHistory::wasFaceKeyRemoved(const SemanticFaceKey& key) const noexcept
{
    if (!key.isMeaningful()) return false;
    for (const auto& rk : m_removedFaceKeys) {
        if (rk.creatorFeatureId == key.creatorFeatureId &&
            rk.role == key.role &&
            rk.instanceIndex == key.instanceIndex) {
            if (key.sketchEntityId >= 0) {
                if (rk.sketchEntityId == key.sketchEntityId) return true;
            } else if (rk.sketchEntityId < 0 &&
                       (key.profileIndex < 0 || rk.profileIndex == key.profileIndex)) {
                return true;
            }
        }
    }
    return false;
}

std::vector<TopoDS_Face> FeatureShapeHistory::findFacesMatching(
    const TopoDS_Shape& currentShape,
    const SemanticFaceKey& targetKey) const
{
    std::vector<TopoDS_Face> exactMatches;
    std::vector<TopoDS_Face> renumberedEntityMatches;
    if (currentShape.IsNull() || targetKey.creatorFeatureId < 0) return exactMatches;

    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(currentShape, TopAbs_FACE, faceMap);
    for (int i = 1; i <= faceMap.Extent(); ++i) {
        const TopoDS_Face f = TopoDS::Face(faceMap(i));
        SemanticFaceKey fk;
        if (!findFaceKey(f, fk)) continue;
        if (fk.creatorFeatureId != targetKey.creatorFeatureId ||
            fk.role != targetKey.role ||
            fk.instanceIndex != targetKey.instanceIndex) continue;

        if (targetKey.sketchEntityId >= 0) {
            if (fk.sketchEntityId >= 0) {
                if (fk.sketchEntityId != targetKey.sketchEntityId) continue;
                if (targetKey.profileIndex < 0 || fk.profileIndex == targetKey.profileIndex) {
                    exactMatches.push_back(f);
                } else {
                    renumberedEntityMatches.push_back(f);
                }
            } else if (targetKey.profileIndex >= 0 && fk.profileIndex == targetKey.profileIndex) {
                renumberedEntityMatches.push_back(f);
            } else if (fk.profileIndex < 0 && fk.role == targetKey.role) {
                renumberedEntityMatches.push_back(f);
            }
        } else {
            if (targetKey.profileIndex < 0 || fk.profileIndex < 0 || fk.profileIndex == targetKey.profileIndex) {
                exactMatches.push_back(f);
            }
        }
    }
    return !exactMatches.empty() ? exactMatches : renumberedEntityMatches;
}

void FeatureShapeHistory::recordPrismProvenance(
    int featureId,
    int profileIndex,
    const TopoDS_Shape& startFace,
    const std::vector<std::pair<TopoDS_Edge, int>>& edgeSketchIds,
    BRepPrimAPI_MakePrism& prism,
    int capAnchorEntityId)
{
    if (featureId < 0 || startFace.IsNull()) return;
    recordCreatorFeature(featureId);

    try {
        TopTools_ListOfShape args;
        args.Append(startFace);
        Handle(BRepTools_History) h = new BRepTools_History(args, prism);
        m_stepHistory = h;
        mergeIntoCumulative(m_cumulativeHistory, h);

        const TopoDS_Shape firstCap = prism.FirstShape(startFace);
        for (TopExp_Explorer exp(firstCap, TopAbs_FACE); exp.More(); exp.Next()) {
            setFaceKey(TopoDS::Face(exp.Current()),
                       {featureId, TopoRole::BottomCap, profileIndex, capAnchorEntityId});
        }
        const TopoDS_Shape lastCap = prism.LastShape(startFace);
        for (TopExp_Explorer exp(lastCap, TopAbs_FACE); exp.More(); exp.Next()) {
            setFaceKey(TopoDS::Face(exp.Current()),
                       {featureId, TopoRole::TopCap, profileIndex, capAnchorEntityId});
        }
        for (const auto& [edge, sketchEntId] : edgeSketchIds) {
            if (edge.IsNull()) continue;
            const TopTools_ListOfShape& gen = prism.Generated(edge);
            for (TopTools_ListIteratorOfListOfShape it(gen); it.More(); it.Next()) {
                for (TopExp_Explorer fExp(it.Value(), TopAbs_FACE); fExp.More(); fExp.Next()) {
                    setFaceKey(TopoDS::Face(fExp.Current()),
                               {featureId, TopoRole::SideWall, profileIndex, sketchEntId});
                }
            }
        }
    } catch (const Standard_Failure&) {
    }
}

void FeatureShapeHistory::recordRevolProvenance(
    int featureId,
    int profileIndex,
    const TopoDS_Shape& startFace,
    const std::vector<std::pair<TopoDS_Edge, int>>& edgeSketchIds,
    BRepPrimAPI_MakeRevol& revol,
    int capAnchorEntityId)
{
    if (featureId < 0 || startFace.IsNull()) return;
    recordCreatorFeature(featureId);

    try {
        TopTools_ListOfShape args;
        args.Append(startFace);
        Handle(BRepTools_History) h = new BRepTools_History(args, revol);
        m_stepHistory = h;
        mergeIntoCumulative(m_cumulativeHistory, h);

        for (TopExp_Explorer exp(revol.FirstShape(startFace), TopAbs_FACE); exp.More(); exp.Next()) {
            setFaceKey(TopoDS::Face(exp.Current()),
                       {featureId, TopoRole::BottomCap, profileIndex, capAnchorEntityId});
        }
        for (TopExp_Explorer exp(revol.LastShape(startFace), TopAbs_FACE); exp.More(); exp.Next()) {
            setFaceKey(TopoDS::Face(exp.Current()),
                       {featureId, TopoRole::TopCap, profileIndex, capAnchorEntityId});
        }
        for (const auto& [edge, sketchEntId] : edgeSketchIds) {
            if (edge.IsNull()) continue;
            const TopTools_ListOfShape& gen = revol.Generated(edge);
            for (TopTools_ListIteratorOfListOfShape it(gen); it.More(); it.Next()) {
                for (TopExp_Explorer fExp(it.Value(), TopAbs_FACE); fExp.More(); fExp.Next()) {
                    setFaceKey(TopoDS::Face(fExp.Current()),
                               {featureId, TopoRole::RevolveFace, profileIndex, sketchEntId});
                }
            }
        }
    } catch (const Standard_Failure&) {
    }
}

void FeatureShapeHistory::recordUpToStlProvenance(
    int featureId,
    int profileIndex,
    const TopoDS_Shape& solid,
    const Geometry::Vector3& extrudeNormal,
    const std::vector<std::pair<TopoDS_Edge, int>>& edgeSketchIds,
    int capAnchorEntityId)
{
    if (featureId < 0 || solid.IsNull()) return;
    recordCreatorFeature(featureId);
    const double nLen = extrudeNormal.length();
    const gp_Dir extDir = (nLen > 1e-9)
        ? gp_Dir(extrudeNormal.x() / nLen, extrudeNormal.y() / nLen, extrudeNormal.z() / nLen)
        : gp_Dir(0.0, 0.0, 1.0);

    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(solid, TopAbs_FACE, faceMap);
    for (int i = 1; i <= faceMap.Extent(); ++i) {
        const TopoDS_Face f = TopoDS::Face(faceMap(i));
        try {
            BRepAdaptor_Surface surf(f);
            if (surf.GetType() == GeomAbs_Plane) {
                gp_Dir fn = surf.Plane().Axis().Direction();
                if (f.Orientation() == TopAbs_REVERSED) fn.Reverse();
                if (fn.Dot(extDir) <= -0.95) {
                    setFaceKey(f, {featureId, TopoRole::BottomCap, profileIndex, capAnchorEntityId});
                    continue;
                }
            }
            int matchedEntId = -1;
            for (const auto& [edge, entId] : edgeSketchIds) {
                if (edge.IsNull() || entId < 0) continue;
                BRepExtrema_DistShapeShape dist(edge, f);
                if (dist.IsDone() && dist.NbSolution() > 0 && dist.Value() <= 1e-3) {
                    matchedEntId = entId;
                    break;
                }
            }
            if (matchedEntId >= 0) {
                setFaceKey(f, {featureId, TopoRole::SideWall, profileIndex, matchedEntId});
            } else {
                // Group STL-trimmed cap faces under one compact StlTrimmedCap key (Blueprint §2.4)
                setFaceKey(f, {featureId, TopoRole::StlTrimmedCap, profileIndex, capAnchorEntityId});
            }
        } catch (const Standard_Failure&) {
        }
    }
}

void FeatureShapeHistory::propagateAcrossCopy(
    const TopoDS_Shape& srcShape,
    const FeatureShapeHistory* srcHistory,
    const TopoDS_Shape& copiedShape)
{
    clear();
    if (!srcHistory || srcShape.IsNull() || copiedShape.IsNull()) return;
    m_stepHistory = srcHistory->m_stepHistory;
    m_cumulativeHistory = srcHistory->m_cumulativeHistory;
    m_recordedCreatorIds = srcHistory->m_recordedCreatorIds;
    m_removedFaceKeys = srcHistory->m_removedFaceKeys;

    TopExp_Explorer expSrc(srcShape, TopAbs_FACE);
    TopExp_Explorer expDst(copiedShape, TopAbs_FACE);
    for (; expSrc.More() && expDst.More(); expSrc.Next(), expDst.Next()) {
        SemanticFaceKey key;
        if (srcHistory->findFaceKey(TopoDS::Face(expSrc.Current()), key)) {
            setFaceKey(TopoDS::Face(expDst.Current()), key);
        }
    }
}

void FeatureShapeHistory::propagateFromParent(
    const TopoDS_Shape& parentShape,
    const FeatureShapeHistory* parentHistory,
    const Handle(BRepTools_History)& stepHist,
    const TopoDS_Shape& resultShape,
    int modifierFeatureId,
    TopoRole generatedFaceRole,
    int generatedProfileIndex)
{
    m_stepHistory = stepHist;
    m_cumulativeHistory.Nullify();
    if (parentHistory) {
        m_recordedCreatorIds = parentHistory->m_recordedCreatorIds;
        m_removedFaceKeys = parentHistory->m_removedFaceKeys;
        if (!parentHistory->m_cumulativeHistory.IsNull()) {
            m_cumulativeHistory = new BRepTools_History();
            m_cumulativeHistory->Merge(parentHistory->m_cumulativeHistory);
        }
    }
    mergeIntoCumulative(m_cumulativeHistory, stepHist);

    if (parentShape.IsNull() || resultShape.IsNull()) return;

    TopTools_IndexedMapOfShape resultFaces;
    TopExp::MapShapes(resultShape, TopAbs_FACE, resultFaces);

    std::vector<SemanticFaceKey> candidateRemoved;
    TopTools_IndexedMapOfShape parentFaces;
    TopExp::MapShapes(parentShape, TopAbs_FACE, parentFaces);

    for (int i = 1; i <= parentFaces.Extent(); ++i) {
        const TopoDS_Face pf = TopoDS::Face(parentFaces(i));
        SemanticFaceKey pKey;
        const bool hadKey = parentHistory && parentHistory->findFaceKey(pf, pKey);

        if (!stepHist.IsNull() && stepHist->IsRemoved(pf)) {
            if (hadKey) candidateRemoved.push_back(pKey);
            continue;
        }
        if (!stepHist.IsNull() && !stepHist->Modified(pf).IsEmpty()) {
            for (TopTools_ListIteratorOfListOfShape it(stepHist->Modified(pf)); it.More(); it.Next()) {
                for (TopExp_Explorer fExp(it.Value(), TopAbs_FACE); fExp.More(); fExp.Next()) {
                    if (hadKey && resultFaces.Contains(fExp.Current())) {
                        setFaceKey(TopoDS::Face(fExp.Current()), pKey);
                    }
                }
            }
        } else if (hadKey && resultFaces.Contains(pf)) {
            setFaceKey(pf, pKey);
        }

        if (modifierFeatureId >= 0 && generatedFaceRole == TopoRole::ShellInnerWall &&
            !stepHist.IsNull() && hadKey && !stepHist->Generated(pf).IsEmpty()) {
            for (TopTools_ListIteratorOfListOfShape it(stepHist->Generated(pf)); it.More(); it.Next()) {
                for (TopExp_Explorer fExp(it.Value(), TopAbs_FACE); fExp.More(); fExp.Next()) {
                    const TopoDS_Face gf = TopoDS::Face(fExp.Current());
                    SemanticFaceKey existing;
                    if (resultFaces.Contains(gf) && !findFaceKey(gf, existing)) {
                        setFaceKey(gf, {modifierFeatureId, TopoRole::ShellInnerWall,
                                        pKey.profileIndex, pKey.sketchEntityId, pKey.instanceIndex});
                    }
                }
            }
        }
    }

    if (modifierFeatureId >= 0 && generatedFaceRole != TopoRole::GenericFace) {
        recordCreatorFeature(modifierFeatureId);
    }
    if (modifierFeatureId >= 0) {
        for (int i = 1; i <= resultFaces.Extent(); ++i) {
            const TopoDS_Face rf = TopoDS::Face(resultFaces(i));
            SemanticFaceKey existing;
            if (!findFaceKey(rf, existing)) {
                setFaceKey(rf, {modifierFeatureId, generatedFaceRole, generatedProfileIndex, -1});
            }
        }
    }

    for (const auto& rk : candidateRemoved) {
        if (findFacesMatching(resultShape, rk).empty()) {
            markFaceKeyRemoved(rk);
        }
    }
}

void FeatureShapeHistory::mergeToolProvenance(
    const TopoDS_Shape& toolShape,
    const FeatureShapeHistory& toolHistory,
    const Handle(BRepTools_History)& boolHist,
    const TopoDS_Shape& resultShape)
{
    if (toolShape.IsNull() || resultShape.IsNull()) return;
    for (int cid : toolHistory.m_recordedCreatorIds) {
        m_recordedCreatorIds.insert(cid);
    }
    TopTools_IndexedMapOfShape resultFaces;
    TopExp::MapShapes(resultShape, TopAbs_FACE, resultFaces);

    TopTools_IndexedMapOfShape toolFaces;
    TopExp::MapShapes(toolShape, TopAbs_FACE, toolFaces);
    for (int i = 1; i <= toolFaces.Extent(); ++i) {
        const TopoDS_Face tf = TopoDS::Face(toolFaces(i));
        SemanticFaceKey tk;
        if (!toolHistory.findFaceKey(tf, tk)) continue;

        if (!boolHist.IsNull() && !boolHist->Modified(tf).IsEmpty()) {
            for (TopTools_ListIteratorOfListOfShape it(boolHist->Modified(tf)); it.More(); it.Next()) {
                for (TopExp_Explorer fExp(it.Value(), TopAbs_FACE); fExp.More(); fExp.Next()) {
                    if (resultFaces.Contains(fExp.Current())) {
                        setFaceKey(TopoDS::Face(fExp.Current()), tk);
                    }
                }
            }
        } else if ((boolHist.IsNull() || !boolHist->IsRemoved(tf)) && resultFaces.Contains(tf)) {
            setFaceKey(tf, tk);
        }
    }
}

void FeatureShapeHistory::absorbBranchHistory(
    const TopoDS_Shape& branchShape,
    const FeatureShapeHistory& branchHistory)
{
    for (int cid : branchHistory.m_recordedCreatorIds) {
        m_recordedCreatorIds.insert(cid);
    }
    if (!branchShape.IsNull()) {
        TopTools_IndexedMapOfShape faces;
        TopExp::MapShapes(branchShape, TopAbs_FACE, faces);
        for (int i = 1; i <= faces.Extent(); ++i) {
            const TopoDS_Face f = TopoDS::Face(faces(i));
            SemanticFaceKey k;
            if (branchHistory.findFaceKey(f, k)) {
                setFaceKey(f, k);
            }
        }
    }
    for (const auto& rk : branchHistory.m_removedFaceKeys) {
        bool aliveInMerged = false;
        for (NCollection_DataMap<TopoDS_Shape, SemanticFaceKey, TopTools_ShapeMapHasher>::Iterator it(m_faceKeys);
             it.More(); it.Next()) {
            const SemanticFaceKey& fk = it.Value();
            if (fk.creatorFeatureId == rk.creatorFeatureId &&
                fk.role == rk.role &&
                fk.instanceIndex == rk.instanceIndex) {
                if (rk.sketchEntityId >= 0 ? (fk.sketchEntityId == rk.sketchEntityId)
                                           : (rk.profileIndex < 0 || fk.profileIndex == rk.profileIndex)) {
                    aliveInMerged = true;
                    break;
                }
            }
        }
        if (!aliveInMerged) {
            markFaceKeyRemoved(rk);
        }
    }
}

} // namespace TubeCAD::Model
