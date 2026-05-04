#include "CutNormalizer.h"

#include <BRepCheck_Analyzer.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Export {

namespace {

gp_Pnt centroidOf(const std::vector<gp_Pnt>& points) {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    for (const auto& point : points) {
        x += point.X();
        y += point.Y();
        z += point.Z();
    }

    const double count = static_cast<double>(points.size());
    return gp_Pnt(x / count, y / count, z / count);
}

TopoDS_Face makeTriangleFace(const gp_Pnt& a, const gp_Pnt& b, const gp_Pnt& c) {
    BRepBuilderAPI_MakePolygon poly;
    poly.Add(a);
    poly.Add(b);
    poly.Add(c);
    poly.Close();

    if (poly.IsDone()) {
        BRepBuilderAPI_MakeFace faceMaker(poly.Wire());
        if (faceMaker.IsDone()) {
            return faceMaker.Face();
        }
    }

    return TopoDS_Face();
}

bool addTriangleFace(BRepBuilderAPI_Sewing& sewing, const gp_Pnt& a, const gp_Pnt& b, const gp_Pnt& c) {
    TopoDS_Face face = makeTriangleFace(a, b, c);
    if (face.IsNull()) {
        return false;
    }

    sewing.Add(face);
    return true;
}

} // namespace

gp_Pnt CutNormalizer::straightPointAt(double s, double theta, double r) const {
    return gp_Pnt(s, r * std::cos(theta), r * std::sin(theta));
}

NormalizedCut CutNormalizer::buildCuttingTool(
    const NotchLoop& loop,
    const std::vector<MaterialPoint>& pts,
    double ro,
    double ri,
    CutNormalizationMode mode) const {
    NormalizedCut out;
    out.id = loop.id;
    out.mode = mode;

    if (mode != CutNormalizationMode::NormalToTubeSurface) {
        out.warnings << QStringLiteral("PreserveOriginalFaceAngle is not implemented; using normalToTubeSurface.");
        out.mode = CutNormalizationMode::NormalToTubeSurface;
    }

    const bool invalidRadii = !std::isfinite(ro) || !std::isfinite(ri) || ro <= 0.0 || ri < 0.0 || ro <= ri;

    if (pts.size() < 3) {
        out.warnings << QStringLiteral("Notch loop has insufficient points for cut normalization.");
    }

    if (invalidRadii) {
        out.warnings << QStringLiteral("Invalid tube radii for cut normalization.");
    }

    bool invalidMaterialPoint = false;
    for (const auto& point : pts) {
        if (!std::isfinite(point.sMm) || !std::isfinite(point.thetaRad) || !std::isfinite(point.radiusMm)) {
            invalidMaterialPoint = true;
            break;
        }
    }

    if (invalidMaterialPoint) {
        out.warnings << QStringLiteral("Notch loop has invalid material points for cut normalization.");
    }

    if (pts.size() < 3 || invalidRadii || invalidMaterialPoint) {
        return out;
    }

    const double innerCutRadius = std::max(0.1, ri - 1.0);
    std::vector<gp_Pnt> outerLoop;
    std::vector<gp_Pnt> innerLoop;
    outerLoop.reserve(pts.size());
    innerLoop.reserve(pts.size());

    for (const auto& point : pts) {
        outerLoop.push_back(straightPointAt(point.sMm, point.thetaRad, ro + 1.0));
        innerLoop.push_back(straightPointAt(point.sMm, point.thetaRad, innerCutRadius));
    }

    BRepBuilderAPI_Sewing sewing(kDistanceToleranceMm);
    const gp_Pnt outerCentroid = centroidOf(outerLoop);
    const gp_Pnt innerCentroid = centroidOf(innerLoop);
    bool failedFace = false;
    for (size_t i = 0; i < pts.size(); ++i) {
        const auto& outerA = outerLoop[i];
        const auto& outerB = outerLoop[(i + 1) % outerLoop.size()];
        const auto& innerA = innerLoop[i];
        const auto& innerB = innerLoop[(i + 1) % innerLoop.size()];

        failedFace = failedFace
            || !addTriangleFace(sewing, outerCentroid, outerA, outerB)
            || !addTriangleFace(sewing, innerCentroid, innerB, innerA)
            || !addTriangleFace(sewing, outerA, outerB, innerB)
            || !addTriangleFace(sewing, outerA, innerB, innerA);
    }

    if (failedFace) {
        out.warnings << QStringLiteral("Failed to build triangulated faces for cut normalization.");
        return out;
    }

    sewing.Perform();
    TopoDS_Shape sewnShape = sewing.SewedShape();

    TopoDS_Shell shell;
    if (!sewnShape.IsNull() && sewnShape.ShapeType() == TopAbs_SHELL) {
        shell = TopoDS::Shell(sewnShape);
    } else {
        TopExp_Explorer shellExplorer(sewnShape, TopAbs_SHELL);
        if (shellExplorer.More()) {
            shell = TopoDS::Shell(shellExplorer.Current());
        }
    }

    if (shell.IsNull()) {
        out.warnings << QStringLiteral("Failed to sew cut normalization faces into a shell.");
        return out;
    }

    BRepBuilderAPI_MakeSolid solidMaker(shell);
    if (!solidMaker.IsDone()) {
        out.warnings << QStringLiteral("Failed to build solid cut normalization tool.");
        return out;
    }

    TopoDS_Solid solid = solidMaker.Solid();
    if (solid.IsNull()) {
        out.warnings << QStringLiteral("Failed to build solid cut normalization tool.");
        return out;
    }

    BRepCheck_Analyzer analyzer(solid);
    if (!analyzer.IsValid()) {
        out.warnings << QStringLiteral("Cut normalization solid failed topology validation.");
        return out;
    }

    out.cuttingTool = solid;
    return out;
}

} // namespace TubeCAD::Export
