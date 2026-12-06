// libs/TubeCAD.Workspace/src/BRepTopologyEdgeBuilder.h
// Private Layer 2 helper: O(E) edge graph & TopoRef v2 extraction sharing precomputed ownerBBox and edgeFaceMap.
#pragma once

#include <TubeCAD/Workspace/BRepTopologyExtractor.h>

#include <NCollection_DataMap.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS_Shape.hxx>

#include <QString>

#include <array>
#include <map>

namespace TubeCAD::Workspace::detail {

struct CachedOwnerBBox {
    bool valid = false;
    std::array<double, 3> mn = {0.0, 0.0, 0.0};
    std::array<double, 3> mx = {0.0, 0.0, 0.0};

    bool normalize(const std::array<double, 3>& pt, std::array<double, 3>& outNorm) const noexcept;
};

void extractSingleShapeEdgesFast(
    const QString& handlePrefix,
    int bodyRefId,
    int creatorFeatureId,
    const TopoDS_Shape& shape,
    const TopoDS_Shape& topoOwnerShape,
    const CachedOwnerBBox& ownerBox,
    const Model::FeatureShapeHistory* history,
    const NCollection_DataMap<TopoDS_Shape, QString, TopTools_ShapeMapHasher>& faceShapeToHandle,
    BodyWingedGraph& outGraph,
    std::map<QString, Model::TopoRef>& outHandleMap,
    EntityShapeLookup* outLookup);

} // namespace TubeCAD::Workspace::detail
