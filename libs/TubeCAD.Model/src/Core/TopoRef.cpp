// libs/TubeCAD.Model/src/Core/TopoRef.cpp
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <BRepGProp_Face.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::Model {

namespace {

struct FaceMetrics {
    TopoDS_Face face;
    TopoGeomKind geomKind = TopoGeomKind::Unknown;
    std::array<double, 3> centroid = {0.0, 0.0, 0.0};
    std::array<double, 3> normal = {0.0, 0.0, 1.0};
    double area = 0.0;
};

double dot3(const std::array<double, 3>& a, const std::array<double, 3>& b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

double dist3(const std::array<double, 3>& a, const std::array<double, 3>& b)
{
    const double dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

bool normalize3(std::array<double, 3>& v)
{
    const double len = std::sqrt(dot3(v, v));
    if (!std::isfinite(len) || len <= 1e-12) return false;
    v[0] /= len;
    v[1] /= len;
    v[2] /= len;
    return true;
}

TopoGeomKind classifySurfaceType(GeomAbs_SurfaceType st)
{
    switch (st) {
        case GeomAbs_Plane:          return TopoGeomKind::Plane;
        case GeomAbs_Cylinder:       return TopoGeomKind::Cylinder;
        case GeomAbs_Cone:           return TopoGeomKind::Cone;
        case GeomAbs_Sphere:         return TopoGeomKind::Sphere;
        case GeomAbs_Torus:          return TopoGeomKind::Torus;
        case GeomAbs_BSplineSurface:
        case GeomAbs_BezierSurface:  return TopoGeomKind::BSplineSurface;
        default:                     return TopoGeomKind::OtherSurface;
    }
}

bool computeFaceMetrics(const TopoDS_Face& face, FaceMetrics& out)
{
    if (face.IsNull()) return false;
    try {
        BRepAdaptor_Surface surf(face);
        const GeomAbs_SurfaceType st = surf.GetType();
        GProp_GProps props;
        if (st == GeomAbs_BSplineSurface || st == GeomAbs_BezierSurface) {
            BRepGProp::SurfaceProperties(face, props, 1e-3);
        } else {
            BRepGProp::SurfaceProperties(face, props);
        }
        const double area = props.Mass();
        if (!std::isfinite(area) || area <= 1e-12) return false;

        const gp_Pnt center = props.CentreOfMass();
        std::array<double, 3> normal = {0.0, 0.0, 1.0};

        out.geomKind = classifySurfaceType(st);
        if (st == GeomAbs_Plane) {
            gp_Dir dir = surf.Plane().Axis().Direction();
            if (face.Orientation() == TopAbs_REVERSED) dir.Reverse();
            normal = {dir.X(), dir.Y(), dir.Z()};
        } else {
            BRepGProp_Face propFace(face);
            Standard_Real u1 = 0.0, u2 = 0.0, v1 = 0.0, v2 = 0.0;
            propFace.Bounds(u1, u2, v1, v2);
            gp_Pnt p;
            gp_Vec nVec;
            propFace.Normal(0.5 * (u1 + u2), 0.5 * (v1 + v2), p, nVec);
            normal = {nVec.X(), nVec.Y(), nVec.Z()};
            if (!normalize3(normal)) return false;
        }

        out.face = face;
        out.centroid = {center.X(), center.Y(), center.Z()};
        out.normal = normal;
        out.area = area;
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

std::vector<FaceMetrics> collectUniqueFaces(const TopoDS_Shape& shape)
{
    std::vector<FaceMetrics> faces;
    if (shape.IsNull()) return faces;
    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(shape, TopAbs_FACE, faceMap);
    faces.reserve(static_cast<std::size_t>(faceMap.Extent()));
    for (int i = 1; i <= faceMap.Extent(); ++i) {
        FaceMetrics metrics;
        if (computeFaceMetrics(TopoDS::Face(faceMap(i)), metrics)) {
            faces.push_back(metrics);
        }
    }
    return faces;
}

} // namespace

bool TopoRefResolver::computeNormalizedBBoxCoords(
    const TopoDS_Shape& ownerShape,
    const std::array<double, 3>& worldPt,
    std::array<double, 3>& outNorm)
{
    if (ownerShape.IsNull()) return false;
    try {
        Bnd_Box box;
        BRepBndLib::Add(ownerShape, box);
        if (box.IsVoid()) return false;
        double mn[3] = {0.0, 0.0, 0.0};
        double mx[3] = {0.0, 0.0, 0.0};
        box.Get(mn[0], mn[1], mn[2], mx[0], mx[1], mx[2]);
        for (int k = 0; k < 3; ++k) {
            const double span = mx[k] - mn[k];
            outNorm[k] = (std::isfinite(span) && span > 1e-6)
                ? std::clamp((worldPt[k] - mn[k]) / span, 0.0, 1.0)
                : 0.5;
        }
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

TopoRef TopoRefResolver::captureFaceRef(
    int bodyId,
    int featureId,
    TopoRole role,
    int sketchEntityId,
    const TopoDS_Face& face,
    const TopoDS_Shape& ownerShape,
    const FeatureShapeHistory* history)
{
    TopoRef ref;
    FaceMetrics metrics;
    if (!computeFaceMetrics(face, metrics)) return ref;

    ref.schemaVer = 2;
    ref.bodyId = bodyId;
    ref.creatorFeatureId = featureId;
    ref.role = role;
    ref.sketchEntityId = sketchEntityId;
    ref.geomKind = metrics.geomKind;
    ref.centroid = metrics.centroid;
    ref.normal = metrics.normal;
    ref.areaOrLength = metrics.area;

    if (history != nullptr) {
        SemanticFaceKey histKey;
        if (history->findFaceKey(face, histKey) && histKey.isMeaningful()) {
            ref.creatorFeatureId = histKey.creatorFeatureId;
            ref.role = histKey.role;
            ref.profileIndex = histKey.profileIndex;
            ref.sketchEntityId = histKey.sketchEntityId;
            ref.instanceIndex = histKey.instanceIndex;
        }
    }
    if (!ownerShape.IsNull() &&
        computeNormalizedBBoxCoords(ownerShape, ref.centroid, ref.bboxNormalizedCentroid)) {
        ref.hasBboxNormalized = true;
    }
    return ref;
}

TopoRef TopoRefResolver::capturePrismCapRef(
    int bodyId,
    int featureId,
    TopoRole capRole,
    const TopoDS_Shape& shape,
    const Geometry::Vector3& extrudeDir,
    const FeatureShapeHistory* history)
{
    TopoRef ref;
    std::array<double, 3> dir = {extrudeDir.x(), extrudeDir.y(), extrudeDir.z()};
    if (shape.IsNull() || !normalize3(dir)) return ref;

    const auto faces = collectUniqueFaces(shape);
    if (faces.empty()) return ref;

    const bool wantTop = (capRole != TopoRole::BottomCap);
    const auto selectCap = [&](bool requireSign) -> const FaceMetrics* {
        const FaceMetrics* best = nullptr;
        double bestProj = wantTop
            ? -std::numeric_limits<double>::infinity()
            : std::numeric_limits<double>::infinity();
        for (const auto& f : faces) {
            const double align = dot3(f.normal, dir);
            const bool ok = requireSign
                ? (wantTop ? (align >= 0.95) : (align <= -0.95))
                : (std::abs(align) >= 0.95);
            if (!ok) continue;
            const double proj = dot3(f.centroid, dir);
            if ((wantTop && proj > bestProj) || (!wantTop && proj < bestProj)) {
                bestProj = proj;
                best = &f;
            }
        }
        return best;
    };

    const FaceMetrics* chosen = selectCap(true);
    if (!chosen) chosen = selectCap(false);
    if (!chosen) return ref;

    return captureFaceRef(bodyId, featureId, capRole, -1, chosen->face, shape, history);
}

TopoResolveResult TopoRefResolver::resolveFace(
    const TopoRef& ref,
    const TopoDS_Shape& currentShape,
    int currentFeatureId,
    const FeatureShapeHistory* history)
{
    TopoResolveResult result;
    if (!ref.isValidRef() || currentShape.IsNull()) {
        result.diagnostic = QStringLiteral("Target shape is empty or reference is uninitialized.");
        return result;
    }

    std::array<double, 3> refNormal = ref.normal;
    if (!normalize3(refNormal)) {
        result.diagnostic = QStringLiteral("Reference normal is degenerate.");
        return result;
    }

    const bool isCap = (ref.role == TopoRole::TopCap || ref.role == TopoRole::BottomCap ||
                        ref.role == TopoRole::TubeStartCap || ref.role == TopoRole::TubeEndCap);
    const bool isCurvedRole = (ref.role == TopoRole::FilletFace || ref.role == TopoRole::RevolveFace ||
                               ref.role == TopoRole::TubeOuterWall || ref.role == TopoRole::TubeInnerWall ||
                               ref.role == TopoRole::TubeNotchCut || ref.role == TopoRole::TubeBendOuter ||
                               ref.role == TopoRole::TubeBendInner ||
                               ref.role == TopoRole::SubDOuterSkin || ref.role == TopoRole::SubDInnerSkin ||
                               ref.role == TopoRole::SubDRim || ref.role == TopoRole::SubDFlange ||
                               ref.role == TopoRole::SubDPanelSeamWall);
    const double minDot = isCap ? 0.95 : (isCurvedRole ? 0.70 : 0.85);

    // === Tier 1 (BRepTools_History Removal) & Tier 2 (SemanticFaceKey Provenance) ===
    const SemanticFaceKey key = ref.semanticFaceKey();
    if (history != nullptr && key.isMeaningful()) {
        if (ref.bodyId < 0 && !history->recordedCreatorIds().empty() &&
            !history->hasCreatorProvenance(key.creatorFeatureId)) {
            result.state = TopoRefState::StaleMissingRef;
            result.diagnostic = QStringLiteral("WARN_MISSING_TOPOREF: Referenced tube member does not match target tube history.");
            return result;
        }
        if (history->wasFaceKeyRemoved(key)) {
            result.state = TopoRefState::StaleMissingRef;
            result.diagnostic = QStringLiteral("WARN_MISSING_TOPOREF: Referenced face was removed by Boolean/Shell history.");
            return result;
        }
        const auto semFaces = history->findFacesMatching(currentShape, key);
        const bool hasUniqueEntityProvenance = (key.sketchEntityId >= 0);
        if (semFaces.empty()) {
            if (history->hasCreatorProvenance(key.creatorFeatureId)) {
                result.state = TopoRefState::StaleMissingRef;
                result.diagnostic = QStringLiteral("WARN_MISSING_TOPOREF: Originating topological entity for face no longer exists.");
                return result;
            }
        } else if (hasUniqueEntityProvenance && semFaces.size() == 1) {
            result.state = TopoRefState::Valid;
            result.shape = semFaces.front();
            result.diagnostic = QStringLiteral("Resolved face via semantic provenance.");
            return result;
        } else {
            struct SemScored { TopoDS_Face face; double score; };
            std::vector<SemScored> semScored;
            const double lenScale = std::max(1.0, std::sqrt(std::max(1.0, ref.areaOrLength)));
            for (const auto& sf : semFaces) {
                FaceMetrics fm;
                if (!computeFaceMetrics(sf, fm)) continue;
                const double align = std::clamp(dot3(fm.normal, refNormal), -1.0, 1.0);
                std::array<double, 3> candNormBBox = {0.5, 0.5, 0.5};
                const bool hasCurNorm = ref.hasBboxNormalized &&
                    computeNormalizedBBoxCoords(currentShape, fm.centroid, candNormBBox);
                const double wDist = dist3(fm.centroid, ref.centroid) / lenScale;
                const double posErr = hasCurNorm
                    ? std::min(wDist, dist3(candNormBBox, ref.bboxNormalizedCentroid) * 2.0)
                    : wDist;
                if (!hasUniqueEntityProvenance) {
                    if (ref.geomKind != TopoGeomKind::Unknown && fm.geomKind != ref.geomKind) continue;
                    if (!std::isfinite(align) || align < minDot) continue;
                    if ((ref.hasBboxNormalized || !isCap) && posErr > 0.70) continue;
                }
                semScored.push_back({sf, posErr + 10.0 * (1.0 - align)});
            }
            if (!semScored.empty()) {
                std::sort(semScored.begin(), semScored.end(),
                          [](const SemScored& a, const SemScored& b) { return a.score < b.score; });
                if (semScored.size() >= 2 && std::abs(semScored[1].score - semScored[0].score) <= 1e-4) {
                    result.state = TopoRefState::Ambiguous;
                    result.shape = semScored[0].face;
                    result.diagnostic = QStringLiteral("WARN_AMBIGUOUS_TOPOREF: Multiple split faces match semantic provenance equally.");
                    return result;
                }
                result.state = TopoRefState::Valid;
                result.shape = semScored[0].face;
                result.diagnostic = QStringLiteral("Resolved split face via semantic provenance + normalized BBox.");
                return result;
            }
            if (history->hasCreatorProvenance(key.creatorFeatureId) || !semFaces.empty()) {
                result.state = TopoRefState::StaleMissingRef;
                result.diagnostic = QStringLiteral("WARN_MISSING_TOPOREF: Referenced face in multi-face feature group no longer exists.");
                return result;
            }
        }
    }

    // === Tier 3 (BRepNet Invariant Geometric Fallback) ===
    const auto faces = collectUniqueFaces(currentShape);
    if (faces.empty()) {
        result.diagnostic = QStringLiteral("No valid faces exist on the rebuilt shape.");
        return result;
    }

    struct Scored { const FaceMetrics* face; double score; };
    std::vector<Scored> candidates;
    const double areaScale = std::max(1.0, ref.areaOrLength);
    const double lenScale = std::max(1.0, std::sqrt(areaScale));

    for (const auto& f : faces) {
        if (ref.geomKind != TopoGeomKind::Unknown && f.geomKind != ref.geomKind) continue;
        const double align = dot3(f.normal, refNormal);
        if (!std::isfinite(align) || align < minDot) continue;

        const std::array<double, 3> delta = {
            f.centroid[0] - ref.centroid[0],
            f.centroid[1] - ref.centroid[1],
            f.centroid[2] - ref.centroid[2]
        };
        const double planeDist = std::abs(dot3(delta, refNormal));
        const double centerDist = dist3(f.centroid, ref.centroid);
        const double relArea = std::abs(f.area - ref.areaOrLength) / areaScale;

        double posTerm = isCap
            ? ((planeDist / lenScale) * 10.0 + (centerDist / lenScale) * 0.25 + relArea * 0.1)
            : ((centerDist / lenScale) * 2.0 + relArea * 0.5);

        if (ref.hasBboxNormalized) {
            std::array<double, 3> candNorm = {0.5, 0.5, 0.5};
            if (computeNormalizedBBoxCoords(currentShape, f.centroid, candNorm)) {
                const double normDist = dist3(candNorm, ref.bboxNormalizedCentroid);
                const double logArea = 0.08 * std::abs(std::log(std::max(1e-9, f.area) / areaScale));
                posTerm = std::min(posTerm, normDist * 4.0 + logArea);
            }
        }

        const double score = (1.0 - align) * 100.0 + posTerm;
        if (!std::isfinite(score)) continue;
        // Guard against snapping to an unrelated distant face when the original face was deleted
        if (ref.hasBboxNormalized && !isCap && score > 3.5) continue;
        candidates.push_back(Scored{&f, score});
    }

    if (candidates.empty()) {
        result.state = TopoRefState::StaleMissingRef;
        result.diagnostic = QStringLiteral("Referenced face could not be matched on rebuilt shape.");
        return result;
    }

    std::sort(candidates.begin(), candidates.end(),
        [](const Scored& a, const Scored& b) { return a.score < b.score; });

    if (candidates.size() >= 2 && std::abs(candidates[1].score - candidates[0].score) <= 1e-4) {
        result.state = TopoRefState::Ambiguous;
        result.shape = candidates[0].face->face;
        result.diagnostic = QStringLiteral("Multiple rebuilt faces match reference equally.");
        return result;
    }

    result.state = TopoRefState::Valid;
    result.shape = candidates[0].face->face;
    result.diagnostic = (currentFeatureId >= 0 && currentFeatureId != ref.creatorFeatureId)
        ? QStringLiteral("Resolved face on downstream feature %1.").arg(currentFeatureId)
        : QStringLiteral("Resolved face unambiguously.");
    return result;
}

} // namespace TubeCAD::Model
