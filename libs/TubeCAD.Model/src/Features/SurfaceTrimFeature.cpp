// libs/TubeCAD.Model/src/Features/SurfaceTrimFeature.cpp
#include <TubeCAD/Model/Features/SurfaceTrimFeature.h>

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

#include <algorithm>
#include <cmath>
#include <vector>

namespace TubeCAD::Model {

namespace {

constexpr double kTwoPi = 6.28318530717958647692;
constexpr double kJoinTolMm = 1e-3;

Eigen::Vector3d faceCenter(const TopoDS_Face& f)
{
    GProp_GProps props;
    BRepGProp::SurfaceProperties(f, props);
    const gp_Pnt p = props.CentreOfMass();
    return Eigen::Vector3d(p.X(), p.Y(), p.Z());
}

void inheritTrimFaceProvenance(int featureId,
                               const IFeature* parent,
                               const TopoDS_Shape& resultShape,
                               FeatureShapeHistory& outHistory)
{
    outHistory.clear();
    if (resultShape.IsNull()) return;
    outHistory.recordCreatorFeature(featureId);

    struct ParentFaceInfo {
        Eigen::Vector3d centroid;
        SemanticFaceKey key;
    };
    std::vector<ParentFaceInfo> parentFaces;
    if (parent && parent->hasShape() && parent->shapeHistory()) {
        outHistory.recordCreatorFeature(parent->id());
        TopTools_IndexedMapOfShape pMap;
        TopExp::MapShapes(parent->shape(), TopAbs_FACE, pMap);
        for (int i = 1; i <= pMap.Extent(); ++i) {
            const TopoDS_Face pf = TopoDS::Face(pMap(i));
            SemanticFaceKey pk;
            if (parent->shapeHistory()->findFaceKey(pf, pk) && pk.isMeaningful()) {
                parentFaces.push_back({faceCenter(pf), pk});
                outHistory.recordCreatorFeature(pk.creatorFeatureId);
            }
        }
    }

    TopTools_IndexedMapOfShape rMap;
    TopExp::MapShapes(resultShape, TopAbs_FACE, rMap);
    for (int i = 1; i <= rMap.Extent(); ++i) {
        const TopoDS_Face rf = TopoDS::Face(rMap(i));
        const Eigen::Vector3d rc = faceCenter(rf);
        double bestDist = 1e9;
        int bestIdx = -1;
        for (size_t j = 0; j < parentFaces.size(); ++j) {
            const double d = (parentFaces[j].centroid - rc).norm();
            if (d < bestDist) {
                bestDist = d;
                bestIdx = static_cast<int>(j);
            }
        }
        if (bestIdx >= 0 && bestDist < 25.0) {
            outHistory.setFaceKey(rf, parentFaces[static_cast<size_t>(bestIdx)].key);
        } else {
            SemanticFaceKey key;
            key.creatorFeatureId = featureId;
            key.role = TopoRole::SubDRim;
            key.profileIndex = 0;
            key.sketchEntityId = i;
            key.instanceIndex = -1;
            outHistory.setFaceKey(rf, key);
        }
    }
}

} // namespace

SurfaceTrimFeature::SurfaceTrimFeature(int id)
    : m_id(id)
    , m_name(QStringLiteral("SurfaceTrim%1").arg(id))
{
}

std::vector<int> SurfaceTrimFeature::dependencies() const
{
    std::vector<int> deps;
    if (m_targetBody) deps.push_back(m_targetBody->id());
    if (m_trimSketch) deps.push_back(m_trimSketch->id());
    return deps;
}

void SurfaceTrimFeature::setTargetBody(IFeature* target)
{
    if (m_targetBody != target) {
        m_targetBody = target;
        m_isDirty = true;
    }
}

void SurfaceTrimFeature::setTrimSketch(Sketch* sketch)
{
    if (m_trimSketch != sketch) {
        m_trimSketch = sketch;
        m_isDirty = true;
    }
}

void SurfaceTrimFeature::setExplicitCurves(const SurfaceBRep::ProjectionPlaneFrame& plane,
                                           const std::vector<SurfaceBRep::SketchCurve2D>& curves)
{
    m_explicitPlane = plane;
    m_explicitCurves = curves;
    m_isDirty = true;
}

void SurfaceTrimFeature::setProjectionMode(SurfaceBRep::ProjectionDirectionMode mode)
{
    if (m_projectionMode != mode) {
        m_projectionMode = mode;
        m_isDirty = true;
    }
}

void SurfaceTrimFeature::setCustomDirection(const Eigen::Vector3d& dir)
{
    m_customDirection = dir;
    m_isDirty = true;
}

void SurfaceTrimFeature::setTrimAction(SurfaceBRep::TrimActionMode action)
{
    if (m_trimAction != action) {
        m_trimAction = action;
        m_isDirty = true;
    }
}

void SurfaceTrimFeature::setSelectionPoints3D(const std::vector<Eigen::Vector3d>& pts)
{
    m_selectionPoints3D = pts;
    m_isDirty = true;
}

void SurfaceTrimFeature::setKeepSidePositive2D(bool keepPos)
{
    if (m_keepSidePositive2D != keepPos) {
        m_keepSidePositive2D = keepPos;
        m_isDirty = true;
    }
}

void SurfaceTrimFeature::setFuzzyTolMm(double tolMm)
{
    m_fuzzyTolMm = tolMm;
    m_isDirty = true;
}

void SurfaceTrimFeature::setCheckBoundarySpan(bool check)
{
    m_checkBoundarySpan = check;
    m_isDirty = true;
}

bool SurfaceTrimFeature::extractProjectionCurvesFromSketch(
    const Sketch& sketch,
    SurfaceBRep::ProjectionPlaneFrame& outFrame,
    std::vector<SurfaceBRep::SketchCurve2D>& outCurves)
{
    outCurves.clear();
    const auto& pln = sketch.plane();
    outFrame = SurfaceBRep::ProjectionPlaneFrame::fromOriginUNormal(
        Eigen::Vector3d(pln.origin().x(), pln.origin().y(), pln.origin().z()),
        Eigen::Vector3d(pln.xAxis().x(), pln.xAxis().y(), pln.xAxis().z()),
        Eigen::Vector3d(pln.normal().x(), pln.normal().y(), pln.normal().z()));
    if (!outFrame.isValid()) return false;

    // 1. Analytic circles -> 36 uniform points (triggers exact Geom_Circle wire in Spike P5)
    for (const SketchCircle* c : sketch.circles()) {
        if (!c || c->isConstruction() || !c->center() || c->radius() <= 1e-6) continue;
        SurfaceBRep::SketchCurve2D curve;
        curve.closed = true;
        constexpr int kCircleSamples = 36;
        curve.points.reserve(kCircleSamples);
        const double cx = c->center()->x();
        const double cy = c->center()->y();
        const double r = c->radius();
        for (int i = 0; i < kCircleSamples; ++i) {
            const double ang = kTwoPi * (static_cast<double>(i) / static_cast<double>(kCircleSamples));
            curve.points.emplace_back(cx + r * std::cos(ang), cy + r * std::sin(ang));
        }
        outCurves.push_back(std::move(curve));
    }

    // 2. Collect open segments from SketchLine & SketchArc
    std::vector<std::vector<Eigen::Vector2d>> segments;
    for (const SketchLine* ln : sketch.lines()) {
        if (!ln || ln->isConstruction() || !ln->startPoint() || !ln->endPoint()) continue;
        const Eigen::Vector2d a(ln->startPoint()->x(), ln->startPoint()->y());
        const Eigen::Vector2d b(ln->endPoint()->x(), ln->endPoint()->y());
        if ((b - a).norm() > 1e-6) segments.push_back({a, b});
    }
    for (const SketchArc* arc : sketch.arcs()) {
        if (!arc || arc->isConstruction() || !arc->center() || !arc->startPoint() || !arc->endPoint()) continue;
        const double r = arc->radius();
        const double sweep = arc->sweepAngle();
        if (r <= 1e-6 || std::abs(sweep) <= 1e-6) continue;
        const int nSteps = std::max(12, static_cast<int>(std::ceil(std::abs(sweep) / (5.0 * kTwoPi / 360.0))));
        const double a0 = arc->startAngle();
        const double cx = arc->center()->x();
        const double cy = arc->center()->y();
        std::vector<Eigen::Vector2d> pts;
        pts.reserve(static_cast<size_t>(nSteps + 1));
        for (int i = 0; i <= nSteps; ++i) {
            const double ang = a0 + sweep * (static_cast<double>(i) / static_cast<double>(nSteps));
            pts.emplace_back(cx + r * std::cos(ang), cy + r * std::sin(ang));
        }
        segments.push_back(std::move(pts));
    }

    // 3. Valence-aware, tangent-aligned segment chaining (order-independent across T-junctions & X-junctions)
    auto endpointDegree = [&](const Eigen::Vector2d& pt) {
        int deg = 0;
        for (const auto& seg : segments) {
            if ((seg.front() - pt).norm() <= kJoinTolMm) ++deg;
            if ((seg.back() - pt).norm() <= kJoinTolMm) ++deg;
        }
        return deg;
    };
    auto unitDir2 = [](const Eigen::Vector2d& a, const Eigen::Vector2d& b) -> Eigen::Vector2d {
        const Eigen::Vector2d d = b - a;
        const double len = d.norm();
        return (len > 1e-12) ? Eigen::Vector2d(d / len) : Eigen::Vector2d::Zero();
    };

    std::vector<bool> used(segments.size(), false);
    for (size_t i = 0; i < segments.size(); ++i) {
        if (used[i]) continue;
        used[i] = true;
        std::vector<Eigen::Vector2d> chain = segments[i];

        auto tryExtendEnd = [&](bool atBack) -> bool {
            const Eigen::Vector2d tip = atBack ? chain.back() : chain.front();
            const Eigen::Vector2d dirIn = atBack
                ? unitDir2(chain[chain.size() - 2ULL], chain.back())
                : unitDir2(chain[1], chain.front());
            const int deg = endpointDegree(tip);
            const double minDot = (deg >= 3) ? 0.7071 : -2.0;

            size_t bestJ = segments.size();
            bool bestReverse = false;
            double bestDot = minDot;
            for (size_t j = 0; j < segments.size(); ++j) {
                if (used[j]) continue;
                const auto& seg = segments[j];
                if ((tip - seg.front()).norm() <= kJoinTolMm) {
                    const double dot = dirIn.dot(unitDir2(seg.front(), seg[1]));
                    if (dot > bestDot) { bestDot = dot; bestJ = j; bestReverse = false; }
                }
                if ((tip - seg.back()).norm() <= kJoinTolMm) {
                    const double dot = dirIn.dot(unitDir2(seg.back(), seg[seg.size() - 2ULL]));
                    if (dot > bestDot) { bestDot = dot; bestJ = j; bestReverse = true; }
                }
            }
            if (bestJ >= segments.size()) return false;
            const auto& seg = segments[bestJ];
            if (atBack) {
                if (!bestReverse) chain.insert(chain.end(), seg.begin() + 1, seg.end());
                else for (auto it = seg.rbegin() + 1; it != seg.rend(); ++it) chain.push_back(*it);
            } else {
                if (bestReverse) chain.insert(chain.begin(), seg.begin(), seg.end() - 1);
                else {
                    std::vector<Eigen::Vector2d> rev(seg.rbegin(), seg.rend() - 1);
                    chain.insert(chain.begin(), rev.begin(), rev.end());
                }
            }
            used[bestJ] = true;
            return true;
        };

        while (tryExtendEnd(true) || tryExtendEnd(false)) {}

        SurfaceBRep::SketchCurve2D curve;
        if (chain.size() >= 3 && (chain.front() - chain.back()).norm() <= kJoinTolMm) {
            chain.pop_back();
            curve.closed = true;
        } else {
            curve.closed = false;
        }
        curve.points = std::move(chain);
        if (curve.points.size() >= 2) {
            outCurves.push_back(std::move(curve));
        }
    }

    return !outCurves.empty();
}

bool SurfaceTrimFeature::recompute()
{
    m_errorMessage.clear();
    m_diagnosticCode.clear();
    m_openEndpointLocations3D.clear();
    m_openEndpointLocations2D.clear();
    m_cutBoundaryEdges.clear();
    m_keptPieceCount = 0;
    m_discardedPieceCount = 0;

    if (m_isSuppressed) {
        m_shape = TopoDS_Shape();
        m_shapeHistory.clear();
        m_isSolid = false;
        m_isValid = true;
        m_isDirty = false;
        return true;
    }

    if (!m_targetBody || !m_targetBody->hasShape()) {
        m_shape = TopoDS_Shape();
        m_shapeHistory.clear();
        m_isSolid = false;
        m_isValid = false;
        m_diagnosticCode = QStringLiteral("ERR_TRIM_MISSING_TARGET");
        m_errorMessage = QStringLiteral("SurfaceTrimFeature requires a valid target body.");
        m_isDirty = false;
        return false;
    }

    SurfaceBRep::TrimBySketchOptions opts;
    if (m_trimSketch) {
        if (m_trimSketch->isDirty()) m_trimSketch->recompute();
        if (!extractProjectionCurvesFromSketch(*m_trimSketch, opts.plane, opts.curves)) {
            m_shape = TopoDS_Shape();
            m_shapeHistory.clear();
            m_isSolid = false;
            m_isValid = false;
            m_diagnosticCode = QStringLiteral("ERR_SPLIT_CURVE_INCOMPLETE");
            m_errorMessage = QStringLiteral("Trim sketch contains no valid non-construction curves.");
            m_isDirty = false;
            return false;
        }
    } else {
        opts.plane = m_explicitPlane;
        opts.curves = m_explicitCurves;
    }

    opts.projectionMode = m_projectionMode;
    opts.customDirection = m_customDirection;
    opts.trimAction = m_trimAction;
    opts.selectionPoints3D = m_selectionPoints3D;
    opts.keepSidePositive2D = m_keepSidePositive2D;
    opts.fuzzyTolMm = m_fuzzyTolMm;
    opts.checkBoundarySpan = m_checkBoundarySpan;

    const SurfaceBRep::TrimBySketchResult res =
        SurfaceBRep::OcctSurfaceTrimSplitOps::trimByProjectedSketch(m_targetBody->shape(), opts);
    return applyPrecomputedResult(res);
}

bool SurfaceTrimFeature::applyPrecomputedResult(const SurfaceBRep::TrimBySketchResult& res)
{
    m_errorMessage.clear();
    m_diagnosticCode.clear();
    m_openEndpointLocations3D = res.openEndpointLocations3D;
    m_openEndpointLocations2D = res.openEndpointLocations2D;
    m_cutBoundaryEdges.clear();
    m_keptPieceCount = 0;
    m_discardedPieceCount = 0;

    if (!res.ok || res.resultShape.IsNull() || !res.isBRepValid) {
        m_shape = TopoDS_Shape();
        m_shapeHistory.clear();
        m_isSolid = false;
        m_isValid = false;
        m_diagnosticCode = QString::fromStdString(res.errorCode.empty()
                                                      ? std::string("ERR_TRIM_FAILED")
                                                      : res.errorCode);
        m_errorMessage = QString::fromStdString(res.errorMessage);
        m_isDirty = false;
        return false;
    }

    m_shape = res.resultShape;
    m_isSolid = res.isSolid;
    m_cutBoundaryEdges = res.cutBoundaryEdges;
    m_keptPieceCount = res.keptPieceCount;
    m_discardedPieceCount = res.discardedPieceCount;
    inheritTrimFaceProvenance(m_id, m_targetBody, m_shape, m_shapeHistory);
    m_isValid = true;
    m_isDirty = false;
    return true;
}

} // namespace TubeCAD::Model
