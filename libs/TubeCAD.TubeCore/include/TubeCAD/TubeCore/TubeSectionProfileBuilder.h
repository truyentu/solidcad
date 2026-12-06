// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeSectionProfileBuilder.h
// Layer-2 SHS/RHS rounded-box hollow tube builder, extended box cutter & Sketch Chain Miter/Butt solver.
#pragma once

#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {
class Sketch;
}

namespace TubeCAD::TubeCore {

struct StructuralSegmentInput {
    Eigen::Vector3d start = Eigen::Vector3d::Zero();
    Eigen::Vector3d end = Eigen::Vector3d(500.0, 0.0, 0.0);
    int sourceEntityId = -1;
};

struct StructuralMemberResult {
    CutWeldMemberSpec spec;
    TopoDS_Shape trimmedShape;
    bool wasTrimmed = false;
};

class TubeSectionProfileBuilder {
public:
    // Computes canonical orthonormal box frame (u=width, v=height, axis) and alignment offset.
    static bool computeBoxSectionFrame(
        const CutWeldMemberSpec& spec,
        Eigen::Vector3d& outAxis,
        Eigen::Vector3d& outU,
        Eigen::Vector3d& outV,
        Eigen::Vector3d& outCenterOffset);

    static double effectiveWidthMm(const CutWeldMemberSpec& spec) noexcept;
    static double effectiveHeightMm(const CutWeldMemberSpec& spec) noexcept;
    static double effectiveOuterCornerRadiusMm(const CutWeldMemberSpec& spec) noexcept;

    // 1-pass MakeFace(outerWire) + Add(innerWire.Reversed()) + MakePrism hollow SHS/RHS solid.
    static bool buildBoxHollowSolid(
        const CutWeldMemberSpec& spec,
        TopoDS_Shape& outShape,
        QString& err,
        Model::FeatureShapeHistory* outHistory = nullptr);

    // Solid (non-hollow) rounded-box cutter extended at both ends for 2-Click Notch & Welding Jig.
    static bool buildExtendedBoxCutter(
        const CutWeldMemberSpec& spec,
        double extensionMm,
        double radialToleranceMm,
        TopoDS_Shape& outCutter,
        QString& err);

    // Extracts non-construction SketchLine segments from a 2D Sketch into 3D world space.
    static std::vector<StructuralSegmentInput> extractSegmentsFromSketch(
        const Model::Sketch& sketch,
        const std::vector<int>& entityIdFilter = {});

    // Builds structural group with automatic +0.75*maxSection corner extension & Miter / Butt trimming.
    static bool buildStructuralGroup(
        const std::vector<StructuralSegmentInput>& segments,
        const CutWeldMemberSpec& templateSpec,
        StructuralCornerMode cornerMode,
        std::vector<StructuralMemberResult>& outResults,
        QString& err);
};

} // namespace TubeCAD::TubeCore
