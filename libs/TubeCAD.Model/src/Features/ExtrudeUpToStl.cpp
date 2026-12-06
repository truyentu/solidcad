// libs/TubeCAD.Model/src/Features/ExtrudeUpToStl.cpp
#include <TubeCAD/Model/Features/ExtrudeUpToStl.h>

#include <BOPAlgo_Splitter.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <GeomAPI_PointsToBSplineSurface.hxx>
#include <GeomAbs_Shape.hxx>
#include <Geom_BSplineSurface.hxx>
#include <ShapeFix_Shape.hxx>
#include <Standard_Failure.hxx>
#include <TColgp_Array2OfPnt.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopAbs_State.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <Eigen/Core>
#include <Eigen/Dense>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::Model {

namespace {

struct ProfileUvBounds {
    double uMin = std::numeric_limits<double>::infinity();
    double uMax = -std::numeric_limits<double>::infinity();
    double vMin = std::numeric_limits<double>::infinity();
    double vMax = -std::numeric_limits<double>::infinity();

    bool isValid() const noexcept
    {
        return std::isfinite(uMin) && std::isfinite(uMax) &&
               std::isfinite(vMin) && std::isfinite(vMax) &&
               (uMax - uMin) > 1e-6 && (vMax - vMin) > 1e-6;
    }

    void include(double u, double v) noexcept
    {
        if (!std::isfinite(u) || !std::isfinite(v)) return;
        uMin = std::min(uMin, u); uMax = std::max(uMax, u);
        vMin = std::min(vMin, v); vMax = std::max(vMax, v);
    }
};

struct HitSample { double u = 0.0, v = 0.0, depth = 0.0, residual = 0.0; };
struct LinearTrend {
    double a = 0.0, b = 0.0, c = 0.0;
    double eval(double u, double v) const noexcept { return a * u + b * v + c; }
};

ProfileUvBounds computeProfileUvBounds(const TopoDS_Face& face, const Geometry::Plane& plane)
{
    ProfileUvBounds bounds;
    for (TopExp_Explorer vExp(face, TopAbs_VERTEX); vExp.More(); vExp.Next()) {
        const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(vExp.Current()));
        const auto [u, v] = plane.toLocal2D(Geometry::Point3(p.X(), p.Y(), p.Z()));
        bounds.include(u, v);
    }
    constexpr int kEdgeSamples = 32;
    for (TopExp_Explorer eExp(face, TopAbs_EDGE); eExp.More(); eExp.Next()) {
        const TopoDS_Edge edge = TopoDS::Edge(eExp.Current());
        if (BRep_Tool::Degenerated(edge)) continue;
        BRepAdaptor_Curve curve(edge);
        const double first = curve.FirstParameter(), last = curve.LastParameter();
        if (!std::isfinite(first) || !std::isfinite(last)) continue;
        for (int s = 0; s <= kEdgeSamples; ++s) {
            const gp_Pnt p = curve.Value(first + (last - first) * (static_cast<double>(s) / kEdgeSamples));
            const auto [u, v] = plane.toLocal2D(Geometry::Point3(p.X(), p.Y(), p.Z()));
            bounds.include(u, v);
        }
    }
    return bounds;
}

LinearTrend fitLinearTrend(const std::vector<HitSample>& hits)
{
    LinearTrend trend;
    if (hits.empty()) return trend;
    double meanU = 0.0, meanV = 0.0, meanDepth = 0.0;
    for (const auto& h : hits) { meanU += h.u; meanV += h.v; meanDepth += h.depth; }
    const double invN = 1.0 / static_cast<double>(hits.size());
    meanU *= invN; meanV *= invN; meanDepth *= invN;
    trend.c = meanDepth;
    if (hits.size() < 3) return trend;

    double suu = 0.0, suv = 0.0, svv = 0.0, sud = 0.0, svd = 0.0;
    for (const auto& h : hits) {
        const double du = h.u - meanU;
        const double dv = h.v - meanV;
        const double dd = h.depth - meanDepth;
        suu += du * du; suv += du * dv; svv += dv * dv;
        sud += du * dd; svd += dv * dd;
    }
    const double det = suu * svv - suv * suv;
    if (!std::isfinite(det) || suu <= 1e-12 || svv <= 1e-12 || det <= 1e-9 * suu * svv) {
        return trend;
    }
    const double a = (svv * sud - suv * svd) / det;
    const double b = (suu * svd - suv * sud) / det;
    const double c = meanDepth - a * meanU - b * meanV;
    if (!std::isfinite(a) || !std::isfinite(b) || !std::isfinite(c)) return trend;
    trend.a = a; trend.b = b; trend.c = c;
    return trend;
}

double interpolateDepthIdw(double u, double v, const LinearTrend& trend, const std::vector<HitSample>& hits)
{
    double weightSum = 0.0, weightedResidual = 0.0;
    for (const auto& h : hits) {
        const double du = u - h.u, dv = v - h.v;
        const double w = 1.0 / (du * du + dv * dv + 1e-6);
        weightSum += w;
        weightedResidual += w * h.residual;
    }
    return trend.eval(u, v) + ((weightSum > 0.0) ? (weightedResidual / weightSum) : 0.0);
}

double solidVolume(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const double vol = std::abs(props.Mass());
    return std::isfinite(vol) ? vol : 0.0;
}

double maxProjectionAlongAxis(const TopoDS_Shape& shape,
                              const Eigen::Vector3d& origin,
                              const Eigen::Vector3d& axis)
{
    double best = -std::numeric_limits<double>::infinity();
    for (TopExp_Explorer vExp(shape, TopAbs_VERTEX); vExp.More(); vExp.Next()) {
        const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(vExp.Current()));
        best = std::max(best, (Eigen::Vector3d(p.X(), p.Y(), p.Z()) - origin).dot(axis));
    }
    return best;
}

bool validateOrFixSolid(TopoDS_Shape& solid)
{
    if (solid.IsNull()) return false;
    if (BRepCheck_Analyzer(solid).IsValid() == Standard_True && solidVolume(solid) > 1e-6) return true;

    ShapeFix_Shape fixer(solid);
    fixer.SetPrecision(1e-4);
    fixer.SetMaxTolerance(1e-2);
    fixer.Perform();
    TopoDS_Shape candidate = fixer.Shape();
    if (candidate.IsNull()) return false;
    if (candidate.ShapeType() != TopAbs_SOLID) {
        TopExp_Explorer exp(candidate, TopAbs_SOLID);
        if (!exp.More()) return false;
        candidate = exp.Current();
    }
    if (BRepCheck_Analyzer(candidate).IsValid() == Standard_True && solidVolume(candidate) > 1e-6) {
        solid = candidate;
        return true;
    }
    return false;
}

TopoDS_Shape selectBaseSolid(const TopoDS_Shape& splitShape,
                             const TopoDS_Face& profileFace,
                             const Eigen::Vector3d& baseCenter,
                             const Eigen::Vector3d& dHat,
                             double minZFootprint)
{
    const Eigen::Vector3d probeVec = baseCenter + (0.3 * minZFootprint) * dHat;
    const gp_Pnt probePnt(probeVec.x(), probeVec.y(), probeVec.z());

    TopoDS_Shape bestSolid;
    double bestFaceDist = std::numeric_limits<double>::infinity();
    double bestCentroidProj = std::numeric_limits<double>::infinity();
    bool bestContainsProbe = false;

    for (TopExp_Explorer exp(splitShape, TopAbs_SOLID); exp.More(); exp.Next()) {
        const TopoDS_Solid cand = TopoDS::Solid(exp.Current());
        if (solidVolume(cand) <= 1e-6) continue;

        double faceDist = std::numeric_limits<double>::infinity();
        BRepExtrema_DistShapeShape distCalc(cand, profileFace);
        if (distCalc.IsDone() && distCalc.NbSolution() > 0) faceDist = distCalc.Value();

        BRepClass3d_SolidClassifier classifier(cand, probePnt, 1e-4);
        const bool containsProbe = (classifier.State() == TopAbs_IN);

        GProp_GProps props;
        BRepGProp::VolumeProperties(cand, props);
        const gp_Pnt com = props.CentreOfMass();
        const double comProj = (Eigen::Vector3d(com.X(), com.Y(), com.Z()) - baseCenter).dot(dHat);

        const bool closerToBase = (faceDist + 1e-3 < bestFaceDist);
        const bool tied = (std::abs(faceDist - bestFaceDist) <= 1e-3);
        const bool betterTie = tied && ((containsProbe && !bestContainsProbe) ||
                                        (containsProbe == bestContainsProbe && comProj < bestCentroidProj));
        if (bestSolid.IsNull() || closerToBase || betterTie) {
            bestSolid = cand;
            bestFaceDist = faceDist;
            bestCentroidProj = comProj;
            bestContainsProbe = containsProbe;
        }
    }
    return (bestFaceDist <= 1e-1) ? bestSolid : TopoDS_Shape();
}

TopoDS_Shape buildTriangulatedCutterShell(
    const StlExtrudeTarget& target, const Scan::QueryFilter& filter,
    const Geometry::Plane& sketchPlane, const Eigen::Vector3d& dHat,
    double weldOffsetGapMm, double gridUMin, double gridUMax,
    double gridVMin, double gridVMax, double maxDepthAll)
{
    Scan::BoundingBox3f rawBox;
    rawBox.min[0] = rawBox.min[1] = rawBox.min[2] = std::numeric_limits<float>::infinity();
    rawBox.max[0] = rawBox.max[1] = rawBox.max[2] = -std::numeric_limits<float>::infinity();
    rawBox.valid = true;
    const double us[2] = {gridUMin, gridUMax};
    const double vs[2] = {gridVMin, gridVMax};
    const double zs[2] = {-1.0, maxDepthAll + 5.0};
    for (double u : us) {
        for (double v : vs) {
            const Geometry::Point3 bp = sketchPlane.toWorld3D(u, v);
            const Eigen::Vector3d base(bp.x(), bp.y(), bp.z());
            for (double z : zs) {
                const Eigen::Vector3d rawPt = target.transform.worldToRaw(base + z * dHat);
                for (int a = 0; a < 3; ++a) {
                    const float c = static_cast<float>(rawPt[a]);
                    if (c < rawBox.min[a]) rawBox.min[a] = c;
                    if (c > rawBox.max[a]) rawBox.max[a] = c;
                }
            }
        }
    }
    std::vector<uint32_t> roiTris;
    target.bvh->queryBox(rawBox, roiTris, &filter);
    if (roiTris.empty() || roiTris.size() > 6000ULL) return TopoDS_Shape();

    BRepBuilderAPI_Sewing sewer(1e-3);
    const float* verts = target.rawMesh->vertexData();
    int added = 0;
    for (uint32_t triIdx : roiTris) {
        const float* vp = verts + static_cast<size_t>(triIdx) * 9ULL;
        const Eigen::Vector3d p0 = target.transform.rawToWorld({vp[0], vp[1], vp[2]}) - weldOffsetGapMm * dHat;
        const Eigen::Vector3d p1 = target.transform.rawToWorld({vp[3], vp[4], vp[5]}) - weldOffsetGapMm * dHat;
        const Eigen::Vector3d p2 = target.transform.rawToWorld({vp[6], vp[7], vp[8]}) - weldOffsetGapMm * dHat;
        if (((p1 - p0).cross(p2 - p0)).norm() <= 1e-6) continue;
        BRepBuilderAPI_MakePolygon poly(gp_Pnt(p0.x(), p0.y(), p0.z()),
                                        gp_Pnt(p1.x(), p1.y(), p1.z()),
                                        gp_Pnt(p2.x(), p2.y(), p2.z()), Standard_True);
        if (!poly.IsDone()) continue;
        BRepBuilderAPI_MakeFace mf(poly.Wire(), Standard_True);
        if (mf.IsDone() && !mf.Face().IsNull()) { sewer.Add(mf.Face()); ++added; }
    }
    if (added == 0) return TopoDS_Shape();
    sewer.Perform();
    const TopoDS_Shape sewed = sewer.SewedShape();
    return (!sewed.IsNull() && TopExp_Explorer(sewed, TopAbs_FACE).More()) ? sewed : TopoDS_Shape();
}

} // namespace

UpToStlResult buildExtrudeUpToStl(
    const TopoDS_Face& profileFace,
    const Geometry::Plane& sketchPlane,
    bool flipDirection,
    double weldOffsetGapMm,
    const StlExtrudeTarget& target,
    int gridResolution)
{
    UpToStlResult result;
    if (!std::isfinite(weldOffsetGapMm) || weldOffsetGapMm < 0.0) {
        result.errorCode = QStringLiteral("ERR_INVALID_WELD_GAP");
        return result;
    }
    if (profileFace.IsNull()) {
        result.errorCode = QStringLiteral("ERR_INVALID_PROFILE");
        return result;
    }
    if (!target.isValid()) {
        result.errorCode = QStringLiteral("ERR_INVALID_STL_TARGET");
        return result;
    }

    const int nGrid = std::clamp(gridResolution, 5, 65);
    const Geometry::Vector3 nGeom = sketchPlane.normal();
    Eigen::Vector3d dHat(nGeom.x(), nGeom.y(), nGeom.z());
    const double nLen = dHat.norm();
    if (!dHat.allFinite() || !std::isfinite(nLen) || nLen <= 1e-9) {
        result.errorCode = QStringLiteral("ERR_INVALID_SKETCH_PLANE");
        return result;
    }
    dHat /= nLen;
    if (flipDirection) dHat = -dHat;

    ProfileUvBounds uvBounds;
    try {
        uvBounds = computeProfileUvBounds(profileFace, sketchPlane);
    } catch (const Standard_Failure& e) {
        result.errorCode = QStringLiteral("ERR_OCCT_EXCEPTION: %1").arg(e.GetMessageString());
        return result;
    }
    if (!uvBounds.isValid()) {
        result.errorCode = QStringLiteral("ERR_DEGENERATE_PROFILE");
        return result;
    }

    const double uSpan = uvBounds.uMax - uvBounds.uMin;
    const double vSpan = uvBounds.vMax - uvBounds.vMin;
    const double margin = std::max(5.0, 0.15 * std::max(uSpan, vSpan));
    const double gridUMin = uvBounds.uMin - margin, gridUMax = uvBounds.uMax + margin;
    const double gridVMin = uvBounds.vMin - margin, gridVMax = uvBounds.vMax + margin;

    Scan::QueryFilter filter;
    filter.frontFacingOnly = false;
    if (target.cropBox.has_value() && target.cropBox->valid) filter.cropBox = &(*target.cropBox);
    if (target.hiddenFlags && !target.hiddenFlags->empty()) filter.hiddenFlags = target.hiddenFlags.get();

    const int totalCells = nGrid * nGrid;
    std::vector<double> uCoords(nGrid, 0.0), vCoords(nGrid, 0.0);
    for (int i = 0; i < nGrid; ++i) {
        const double frac = static_cast<double>(i) / static_cast<double>(nGrid - 1);
        uCoords[i] = gridUMin + frac * (gridUMax - gridUMin);
        vCoords[i] = gridVMin + frac * (gridVMax - gridVMin);
    }

    std::vector<double> depths(totalCells, 0.0);
    std::vector<uint8_t> hasHit(totalCells, 0U);
    std::vector<HitSample> validHits;
    validHits.reserve(totalCells);

    int totalHitCount = 0, footprintTotal = 0, footprintHits = 0;
    for (int i = 0; i < nGrid; ++i) {
        const double u = uCoords[i];
        const bool inU = (u >= uvBounds.uMin - 1e-6 && u <= uvBounds.uMax + 1e-6);
        for (int j = 0; j < nGrid; ++j) {
            const double v = vCoords[j];
            const bool inFootprint = inU && (v >= uvBounds.vMin - 1e-6 && v <= uvBounds.vMax + 1e-6);
            if (inFootprint) ++footprintTotal;

            const Geometry::Point3 basePt = sketchPlane.toWorld3D(u, v);
            const Eigen::Vector3d baseWorld(basePt.x(), basePt.y(), basePt.z());
            Eigen::Vector3d rawOrig, rawDir;
            if (!target.transform.worldRayToRaw(baseWorld - 1e-3 * dHat, dHat, rawOrig, rawDir)) continue;

            Scan::RayHit hit;
            if (!target.bvh->raycast(rawOrig, rawDir, hit, &filter)) continue;

            const double depth = (target.transform.rawToWorld(hit.position) - baseWorld).dot(dHat);
            if (!std::isfinite(depth) || depth <= 1e-4) continue;

            const int idx = i * nGrid + j;
            depths[idx] = depth;
            hasHit[idx] = 1U;
            ++totalHitCount;
            if (inFootprint) ++footprintHits;
            validHits.push_back({u, v, depth, 0.0});
        }
    }

    if (totalHitCount == 0) {
        result.missRatio = 1.0;
        result.errorCode = QStringLiteral("ERR_NO_STL_INTERSECTION");
        return result;
    }

    const double missRatio = (footprintTotal > 0)
        ? (static_cast<double>(footprintTotal - footprintHits) / static_cast<double>(footprintTotal))
        : (static_cast<double>(totalCells - totalHitCount) / static_cast<double>(totalCells));
    result.missRatio = missRatio;
    if (missRatio > 0.60) {
        result.errorCode = QStringLiteral("ERR_INSUFFICIENT_STL_SUPPORT");
        return result;
    }
    if (missRatio > 0.15) {
        result.warningCode = QStringLiteral("WARN_STL_HOLE_INTERPOLATED");
    }

    // First-order detrended IDW (p = 2, w = 1 / (d^2 + 1e-6)) preserves planar slopes across scan holes
    if (totalHitCount < totalCells) {
        const LinearTrend trend = fitLinearTrend(validHits);
        for (auto& h : validHits) h.residual = h.depth - trend.eval(h.u, h.v);
        for (int i = 0; i < nGrid; ++i) {
            for (int j = 0; j < nGrid; ++j) {
                const int idx = i * nGrid + j;
                if (hasHit[idx] == 0U) {
                    depths[idx] = interpolateDepthIdw(uCoords[i], vCoords[j], trend, validHits);
                }
            }
        }
    }

    double minZFootprint = std::numeric_limits<double>::infinity();
    double maxZFootprint = -std::numeric_limits<double>::infinity();
    double maxDepthAll = -std::numeric_limits<double>::infinity();
    for (int i = 0; i < nGrid; ++i) {
        const bool inU = (uCoords[i] >= uvBounds.uMin - 1e-6 && uCoords[i] <= uvBounds.uMax + 1e-6);
        for (int j = 0; j < nGrid; ++j) {
            const double depth = depths[i * nGrid + j];
            if (!std::isfinite(depth)) {
                result.errorCode = QStringLiteral("ERR_NON_FINITE_DEPTH");
                return result;
            }
            maxDepthAll = std::max(maxDepthAll, depth);
            const bool inFootprint = inU && (vCoords[j] >= uvBounds.vMin - 1e-6 && vCoords[j] <= uvBounds.vMax + 1e-6);
            if (inFootprint || footprintTotal == 0) {
                const double z = depth - weldOffsetGapMm;
                minZFootprint = std::min(minZFootprint, z);
                maxZFootprint = std::max(maxZFootprint, z);
            }
        }
    }
    if (!std::isfinite(minZFootprint) || minZFootprint <= 0.1) {
        result.errorCode = QStringLiteral("ERR_GAP_EXCEEDS_CLEARANCE");
        return result;
    }

    result.minClearanceDepthMm = minZFootprint;
    result.maxClearanceDepthMm = maxZFootprint;

    try {
        TColgp_Array2OfPnt gridPoints(1, nGrid, 1, nGrid);
        for (int i = 0; i < nGrid; ++i) {
            for (int j = 0; j < nGrid; ++j) {
                const double z = depths[i * nGrid + j] - weldOffsetGapMm;
                const Geometry::Point3 bp = sketchPlane.toWorld3D(uCoords[i], vCoords[j]);
                gridPoints.SetValue(i + 1, j + 1, gp_Pnt(bp.x() + z * dHat.x(), bp.y() + z * dHat.y(), bp.z() + z * dHat.z()));
            }
        }

        TopoDS_Shape cutterTool;
        GeomAPI_PointsToBSplineSurface approx(gridPoints, 3, 3, GeomAbs_C2, 0.15);
        if (!approx.IsDone()) approx.Init(gridPoints, 2, 3, GeomAbs_C1, 0.5);
        if (approx.IsDone()) {
            BRepBuilderAPI_MakeFace makeCutter(approx.Surface(), 1e-4);
            if (makeCutter.IsDone() && !makeCutter.Face().IsNull()) cutterTool = makeCutter.Face();
        }
        if (cutterTool.IsNull()) {
            cutterTool = buildTriangulatedCutterShell(
                target, filter, sketchPlane, dHat, weldOffsetGapMm,
                gridUMin, gridUMax, gridVMin, gridVMax, maxDepthAll);
            if (cutterTool.IsNull()) {
                result.errorCode = QStringLiteral("ERR_BSPLINE_SURFACE_FIT_FAILED");
                return result;
            }
        }

        const double hMax = std::max(maxDepthAll, maxZFootprint) + 15.0;
        BRepPrimAPI_MakePrism prism(profileFace, gp_Vec(dHat.x() * hMax, dHat.y() * hMax, dHat.z() * hMax), Standard_True);
        if (!prism.IsDone() || prism.Shape().IsNull()) {
            result.errorCode = QStringLiteral("ERR_PRISM_BUILD_FAILED");
            return result;
        }

        BOPAlgo_Splitter splitter;
        splitter.AddArgument(prism.Shape());
        splitter.AddTool(cutterTool);
        splitter.SetFuzzyValue(1e-3);
        splitter.SetNonDestructive(Standard_True);
        splitter.Perform();
        if (splitter.HasErrors() || splitter.Shape().IsNull()) {
            result.errorCode = QStringLiteral("ERR_BOP_SPLIT_FAILED");
            return result;
        }

        const Geometry::Point3 cg = sketchPlane.toWorld3D(0.5 * (uvBounds.uMin + uvBounds.uMax),
                                                          0.5 * (uvBounds.vMin + uvBounds.vMax));
        const Eigen::Vector3d baseCenter(cg.x(), cg.y(), cg.z());
        TopoDS_Shape chosen = selectBaseSolid(splitter.Shape(), profileFace, baseCenter, dHat, minZFootprint);
        if (chosen.IsNull()) {
            result.errorCode = QStringLiteral("ERR_NO_VALID_SPLIT_SOLID");
            return result;
        }

        const double chosenMaxProj = maxProjectionAlongAxis(chosen, baseCenter, dHat);
        if (!std::isfinite(chosenMaxProj) || chosenMaxProj > maxZFootprint + 5.0) {
            result.errorCode = QStringLiteral("ERR_CUTTER_DID_NOT_SPLIT_PRISM");
            return result;
        }
        if (!validateOrFixSolid(chosen)) {
            result.errorCode = QStringLiteral("ERR_INVALID_RESULT_SOLID");
            return result;
        }

        result.solid = chosen;
        result.success = true;
    } catch (const Standard_Failure& e) {
        result.solid = TopoDS_Shape();
        result.errorCode = QStringLiteral("ERR_OCCT_EXCEPTION: %1").arg(e.GetMessageString());
        return result;
    }

    return result;
}

} // namespace TubeCAD::Model
