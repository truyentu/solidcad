// libs/TubeCAD.SurfaceBRep/src/OcctFaceProvenanceTracker.cpp
// Private Layer 2 helper: Traces TopoDS_Face identity through BRepBuilderAPI_Sewing & ShapeFix_Shape.
// STRICT LAYER PURITY: ZERO Qt, ZERO VTK.

#include "OcctFaceProvenanceTracker.h"

#include <TubeCAD/SubDCore/SubDCage.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListIteratorOfListOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Pnt.hxx>

#include <Eigen/Core>

#include <algorithm>
#include <limits>
#include <vector>

namespace TubeCAD::SurfaceBRep::Detail {

namespace {

Eigen::Vector3d computeFaceCentroid(const TopoDS_Shape& faceShape)
{
    if (faceShape.IsNull()) return Eigen::Vector3d::Zero();
    try {
        GProp_GProps props;
        BRepGProp::SurfaceProperties(faceShape, props);
        const gp_Pnt c = props.CentreOfMass();
        return Eigen::Vector3d(c.X(), c.Y(), c.Z());
    } catch (const Standard_Failure&) {
        return Eigen::Vector3d::Zero();
    }
}

void assignEntry(FaceProvenanceEntry& dst, int faceIdx1Based, const InputFaceProvenance& src)
{
    dst.faceIndex = faceIdx1Based;
    dst.packedGroup = src.groupTag;
    dst.skinLayer = SubDCore::SubDCage::unpackSkinLayer(src.groupTag);
    dst.userRegionId = SubDCore::SubDCage::unpackUserRegion(src.groupTag);
    dst.baseFaceIds = src.baseFaceIds;
    std::sort(dst.baseFaceIds.begin(), dst.baseFaceIds.end());
    dst.baseFaceIds.erase(std::unique(dst.baseFaceIds.begin(), dst.baseFaceIds.end()), dst.baseFaceIds.end());
    dst.primaryBaseFaceId = dst.baseFaceIds.empty() ? -1 : dst.baseFaceIds.front();
}

void collectTracedFaces(const TopoDS_Shape& shape,
                        const Handle(ShapeBuild_ReShape)& fixContext,
                        std::vector<TopoDS_Face>& outFaces)
{
    if (shape.IsNull()) return;
    if (fixContext.IsNull()) {
        for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
            outFaces.push_back(TopoDS::Face(exp.Current()));
        }
        return;
    }
    try {
        const TopoDS_Shape applied = fixContext->Apply(shape);
        if (!applied.IsNull()) {
            for (TopExp_Explorer exp(applied, TopAbs_FACE); exp.More(); exp.Next()) {
                outFaces.push_back(TopoDS::Face(exp.Current()));
            }
        }
    } catch (const Standard_Failure&) {
        for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
            outFaces.push_back(TopoDS::Face(exp.Current()));
        }
    }
}

} // namespace

FaceProvenanceMap buildFaceProvenanceMap(
    const std::vector<InputFaceProvenance>& inputFaces,
    const BRepBuilderAPI_Sewing& sewer,
    const Handle(ShapeBuild_ReShape)& fixContext,
    const TopoDS_Shape& finalShape)
{
    FaceProvenanceMap out;
    if (finalShape.IsNull()) return out;

    TopTools_IndexedMapOfShape finalFaces;
    TopExp::MapShapes(finalShape, TopAbs_FACE, finalFaces);
    const int nFinal = finalFaces.Extent();
    if (nFinal <= 0) return out;

    out.resize(static_cast<size_t>(nFinal));
    std::vector<uint8_t> matched(static_cast<size_t>(nFinal), 0U);
    for (int i = 1; i <= nFinal; ++i) {
        out[static_cast<size_t>(i - 1)].faceIndex = i;
    }

    auto bindIfFinal = [&](const TopoDS_Face& candidate, const InputFaceProvenance& src) {
        if (candidate.IsNull()) return;
        const int idx = finalFaces.FindIndex(candidate);
        if (idx >= 1 && idx <= nFinal && matched[static_cast<size_t>(idx - 1)] == 0U) {
            assignEntry(out[static_cast<size_t>(idx - 1)], idx, src);
            matched[static_cast<size_t>(idx - 1)] = 1U;
        }
    };

    // Pass 1: Direct topological tracking through BRepBuilderAPI_Sewing::Modified / ModifiedSubShape & ShapeFix Context
    for (const auto& src : inputFaces) {
        if (src.inputFace.IsNull()) continue;

        std::vector<TopoDS_Face> traced;
        try {
            if (sewer.IsModified(src.inputFace)) {
                collectTracedFaces(sewer.Modified(src.inputFace), fixContext, traced);
            }
            if (sewer.IsModifiedSubShape(src.inputFace)) {
                collectTracedFaces(sewer.ModifiedSubShape(src.inputFace), fixContext, traced);
            }
        } catch (const Standard_Failure&) {
            collectTracedFaces(src.inputFace, fixContext, traced);
        }

        // Also check direct identity in case sewing kept the face TShape verbatim
        collectTracedFaces(src.inputFace, fixContext, traced);

        for (const auto& tf : traced) {
            bindIfFinal(tf, src);
        }
    }

    // Pass 2: Deterministic geometric centroid fallback for any face rebuilt without ReShape history
    bool anyUnmatched = false;
    for (uint8_t m : matched) {
        if (m == 0U) { anyUnmatched = true; break; }
    }
    if (anyUnmatched && !inputFaces.empty()) {
        std::vector<Eigen::Vector3d> inputCentroids(inputFaces.size());
        for (size_t k = 0; k < inputFaces.size(); ++k) {
            inputCentroids[k] = computeFaceCentroid(inputFaces[k].inputFace);
        }
        for (int i = 1; i <= nFinal; ++i) {
            if (matched[static_cast<size_t>(i - 1)] != 0U) continue;
            const Eigen::Vector3d fc = computeFaceCentroid(finalFaces(i));
            size_t bestK = 0;
            double bestD2 = std::numeric_limits<double>::infinity();
            for (size_t k = 0; k < inputCentroids.size(); ++k) {
                const double d2 = (fc - inputCentroids[k]).squaredNorm();
                if (d2 < bestD2) {
                    bestD2 = d2;
                    bestK = k;
                }
            }
            assignEntry(out[static_cast<size_t>(i - 1)], i, inputFaces[bestK]);
            matched[static_cast<size_t>(i - 1)] = 1U;
        }
    }

    return out;
}

std::vector<int> collectInvalidFaceIndices(const TopoDS_Shape& shape)
{
    std::vector<int> invalid;
    if (shape.IsNull()) return invalid;
    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(shape, TopAbs_FACE, faceMap);
    for (int i = 1; i <= faceMap.Extent(); ++i) {
        try {
            if (BRepCheck_Analyzer(faceMap(i), Standard_True).IsValid() != Standard_True) {
                invalid.push_back(i);
            }
        } catch (const Standard_Failure&) {
            invalid.push_back(i);
        }
    }
    return invalid;
}

} // namespace TubeCAD::SurfaceBRep::Detail
