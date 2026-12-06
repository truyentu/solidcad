// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeFeatureHistory.h
// Layer 2 Tier 1/2 TopoRef v2 provenance builder & BRepTools_History propagator for TubeFrameMember (ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <BRepTools_History.hxx>
#include <TopoDS_Shape.hxx>

#include <algorithm>

namespace TubeCAD::TubeCore {

// Consistent positive creatorFeatureId namespace for tubes (disjoint from solid PartDocument feature IDs).
inline constexpr int kTubeCreatorFeatureIdBase = 1000000;

inline int tubeCreatorFeatureId(int memberId) noexcept
{
    return kTubeCreatorFeatureIdBase + std::max(0, memberId);
}

class TubeFeatureHistory {
public:
    static void recordCutWeldTubeProvenance(
        int memberId,
        const CutWeldMemberSpec& spec,
        const TopoDS_Shape& hollowSolid,
        const Handle(BRepTools_History)& cutHist,
        Model::FeatureShapeHistory& outHistory);

    static void recordBentTubeProvenance(
        int memberId,
        const BentTubeSpec& spec,
        const BentTubeValidationReport& report,
        const TopoDS_Shape& hollowSolid,
        const Handle(BRepTools_History)& cutHist,
        Model::FeatureShapeHistory& outHistory);

    static void propagateTubeNotchHistory(
        int branchId,
        int headerId,
        const TopoDS_Shape& beforeCopyShape,
        const Model::FeatureShapeHistory* beforeHistory,
        const TopoDS_Shape& copiedArgShape,
        const Handle(BRepTools_History)& notchStepHist,
        const TopoDS_Shape& keptSolid,
        const TopoDS_Shape& finalCopiedSolid,
        Model::FeatureShapeHistory& outHistory);

    static void classifyDeserializedNotchedTube(
        const TubeFrameMember& member,
        const TopoDS_Shape& notchedShape,
        Model::FeatureShapeHistory& outHistory,
        const TubeFrameAssembly* assembly = nullptr);
};

} // namespace TubeCAD::TubeCore
