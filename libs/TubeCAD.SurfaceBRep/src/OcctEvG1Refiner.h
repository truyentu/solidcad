// libs/TubeCAD.SurfaceBRep/src/OcctEvG1Refiner.h
// Private Layer 2 helper: Exact C0-preserving, G1-refined 3x3-span cubic B-Spline fit
// for irregular EV endcap patches using OpenSubdiv::Bfr::Surface<double>.
#pragma once

#include <TubeCAD/SubDCore/ISubDEvaluator.h>
#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>

#include <Geom_BSplineSurface.hxx>

namespace TubeCAD::SurfaceBRep::Detail {

/**
 * @brief Refines a single irregular ENDCAP_BSPLINE_BASIS patch into a 3x3-span
 *        clamped cubic Geom_BSplineSurface on domain [0, 1] x [0, 1] with knots
 *        [0, 0, 0, 0, 1/3, 2/3, 1, 1, 1, 1].
 *
 * The 20 outer boundary poles are locked to exact Boehm knot-insertion of the
 * patch's original cubic boundary curves (guaranteeing 0.0 mm C0 seam match),
 * while the 16 interior poles are solved via 16x16 Eigen::LDLT least squares
 * against exact Bfr::Surface<double> positions and cross-boundary derivatives.
 */
Handle(Geom_BSplineSurface) buildBfrG1RefinedEndcapSurface(
    const SubDCore::BSplinePatchData& patch,
    const SubDCore::OpenSubdivEvaluator& evaluator);

} // namespace TubeCAD::SurfaceBRep::Detail
