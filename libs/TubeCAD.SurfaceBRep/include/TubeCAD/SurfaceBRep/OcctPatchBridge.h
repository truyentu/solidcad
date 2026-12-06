// libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/OcctPatchBridge.h
// Layer 2 concrete Direct C2 Boehm-clamped B-Spline & ENDCAP_BSPLINE_BASIS OCCT bridge.
#pragma once

#include <TubeCAD/SurfaceBRep/ISubDToBRepBridge.h>

#include <Geom_BSplineSurface.hxx>
#include <TopoDS_Face.hxx>

#include <vector>

namespace TubeCAD::SurfaceBRep {

class OcctPatchBridge final : public ISubDToBRepBridge {
public:
    OcctPatchBridge() = default;
    ~OcctPatchBridge() override = default;

    BRepConversionResult convert(const SubDCore::SubDCage& cage,
                                 const BRepConversionOptions& opts = {}) const override;

    // Exact 1D Boehm endpoint clamping: uniform knots [-3..M+3] -> clamped [0,0,0,0,1..M-1,M,M,M,M]
    static std::vector<Eigen::Vector3d> clampUniformCubicRow(
        const std::vector<Eigen::Vector3d>& uniformPoles);

    // Build a direct C2 clamped cubic Geom_BSplineSurface from an (M+3)x(N+3) uniform pole grid
    // (row-major: row v in [0..N+2], col u in [0..M+2]). Never uses buggy 3-arg CompBezierSurfacesToBSplineSurface.
    static Handle(Geom_BSplineSurface) buildDirectC2BSplineSurface(
        int numSpansU, int numSpansV,
        const std::vector<Eigen::Vector3d>& uniformGridRowMajor);

    // Build a single TopoDS_Face with explicit t=0.5 edge splitting on flagged transition edges
    static TopoDS_Face buildFaceWithTransitionSplits(
        const Handle(Geom_BSplineSurface)& surf,
        uint8_t transitionMask,
        int& outSplitsAdded);
};

} // namespace TubeCAD::SurfaceBRep
