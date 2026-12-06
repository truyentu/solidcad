// libs/TubeCAD.Model/include/TubeCAD/Model/Core/FeatureShapeHistory.h
#pragma once

#include <TubeCAD/Model/Core/TopoRef.h>

#include <BRepTools_History.hxx>
#include <NCollection_DataMap.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <set>
#include <utility>
#include <vector>

class BRepPrimAPI_MakePrism;
class BRepPrimAPI_MakeRevol;

namespace TubeCAD::Model {

/**
 * @brief Lightweight OCCT BRepTools_History + SemanticFaceKey provenance table per solid feature.
 *
 * Implements Tier 1 (BRepTools_History Modified / Generated / IsRemoved) and Tier 2
 * (SemanticFaceKey provenance propagation) of TopoRef v2 in pure Layer 2 (0% VTK/QtGui).
 */
class FeatureShapeHistory {
public:
    FeatureShapeHistory() = default;
    ~FeatureShapeHistory() = default;

    void clear();

    void recordCreatorFeature(int featureId);
    bool hasCreatorProvenance(int creatorFeatureId) const noexcept;
    const std::set<int>& recordedCreatorIds() const noexcept { return m_recordedCreatorIds; }

    void setFaceKey(const TopoDS_Face& face, const SemanticFaceKey& key);
    bool findFaceKey(const TopoDS_Face& face, SemanticFaceKey& outKey) const;

    std::vector<TopoDS_Face> findFacesMatching(
        const TopoDS_Shape& currentShape,
        const SemanticFaceKey& targetKey) const;

    void markFaceKeyRemoved(const SemanticFaceKey& key);
    bool wasFaceKeyRemoved(const SemanticFaceKey& key) const noexcept;

    void setStepHistory(const Handle(BRepTools_History)& hist) { m_stepHistory = hist; }
    const Handle(BRepTools_History)& stepHistory() const noexcept { return m_stepHistory; }
    const Handle(BRepTools_History)& cumulativeHistory() const noexcept { return m_cumulativeHistory; }

    void recordPrismProvenance(
        int featureId,
        int profileIndex,
        const TopoDS_Shape& startFace,
        const std::vector<std::pair<TopoDS_Edge, int>>& edgeSketchIds,
        BRepPrimAPI_MakePrism& prism,
        int capAnchorEntityId = -1);

    void recordRevolProvenance(
        int featureId,
        int profileIndex,
        const TopoDS_Shape& startFace,
        const std::vector<std::pair<TopoDS_Edge, int>>& edgeSketchIds,
        BRepPrimAPI_MakeRevol& revol,
        int capAnchorEntityId = -1);

    void recordUpToStlProvenance(
        int featureId,
        int profileIndex,
        const TopoDS_Shape& solid,
        const Geometry::Vector3& extrudeNormal,
        const std::vector<std::pair<TopoDS_Edge, int>>& edgeSketchIds,
        int capAnchorEntityId = -1);

    void propagateAcrossCopy(
        const TopoDS_Shape& srcShape,
        const FeatureShapeHistory* srcHistory,
        const TopoDS_Shape& copiedShape);

    void propagateFromParent(
        const TopoDS_Shape& parentShape,
        const FeatureShapeHistory* parentHistory,
        const Handle(BRepTools_History)& stepHist,
        const TopoDS_Shape& resultShape,
        int modifierFeatureId = -1,
        TopoRole generatedFaceRole = TopoRole::GenericFace,
        int generatedProfileIndex = -1);

    void mergeToolProvenance(
        const TopoDS_Shape& toolShape,
        const FeatureShapeHistory& toolHistory,
        const Handle(BRepTools_History)& boolHist,
        const TopoDS_Shape& resultShape);

    void absorbBranchHistory(
        const TopoDS_Shape& branchShape,
        const FeatureShapeHistory& branchHistory);

private:
    Handle(BRepTools_History) m_stepHistory;
    Handle(BRepTools_History) m_cumulativeHistory;
    NCollection_DataMap<TopoDS_Shape, SemanticFaceKey, TopTools_ShapeMapHasher> m_faceKeys;
    std::set<int> m_recordedCreatorIds;
    std::vector<SemanticFaceKey> m_removedFaceKeys;
};

} // namespace TubeCAD::Model
