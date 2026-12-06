// libs/TubeCAD.SurfaceBRep/src/SurfaceBRepMetrics.cpp
// Layer 2 headless OCCT limit-surface deviation (incl. EV endcap interiors) and topology-exact G1 measurement.

#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <Geom2d_Curve.hxx>
#include <Geom_Surface.hxx>
#include <ShapeAnalysis_Surface.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace TubeCAD::SurfaceBRep {

namespace {

constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;

bool sampleFaceNormalAtEdge(const TopoDS_Edge& edge,
                            const TopoDS_Face& face,
                            double tParam,
                            Eigen::Vector3d& outNormal)
{
    Standard_Real first = 0.0, last = 0.0;
    Handle(Geom2d_Curve) pcurve = BRep_Tool::CurveOnSurface(edge, face, first, last);
    if (pcurve.IsNull()) return false;
    const gp_Pnt2d uv = pcurve->Value(first + tParam * (last - first));
    BRepLProp_SLProps props(BRepAdaptor_Surface(face, Standard_True), uv.X(), uv.Y(), 1, 1e-7);
    if (!props.IsNormalDefined()) return false;
    gp_Dir n = props.Normal();
    if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
    outNormal = Eigen::Vector3d(n.X(), n.Y(), n.Z()).normalized();
    return outNormal.allFinite();
}

bool sampleEdgePointOnFace(const TopoDS_Edge& edge,
                           const TopoDS_Face& face,
                           double tParam,
                           Eigen::Vector3d& outPt)
{
    Standard_Real first = 0.0, last = 0.0;
    Handle(Geom2d_Curve) pcurve = BRep_Tool::CurveOnSurface(edge, face, first, last);
    if (pcurve.IsNull()) return false;
    const gp_Pnt2d uv = pcurve->Value(first + tParam * (last - first));
    BRepAdaptor_Surface surf(face, Standard_True);
    const gp_Pnt p = surf.Value(uv.X(), uv.Y());
    outPt = {p.X(), p.Y(), p.Z()};
    return outPt.allFinite();
}

double edgeMaxDihedralAngleDeg(const TopoDS_Edge& edge,
                               const TopoDS_Face& f1,
                               const TopoDS_Face& f2)
{
    static constexpr double kSamples[5] = {0.15, 0.325, 0.5, 0.675, 0.85};
    double maxAng = 0.0;
    bool gotAny = false;
    for (double t : kSamples) {
        Eigen::Vector3d n1, n2;
        if (!sampleFaceNormalAtEdge(edge, f1, t, n1)) continue;
        if (!sampleFaceNormalAtEdge(edge, f2, t, n2)) continue;
        const double d = std::clamp(n1.dot(n2), -1.0, 1.0);
        maxAng = std::max(maxAng, std::acos(d) * kRadToDeg);
        gotAny = true;
    }
    return gotAny ? maxAng : -1.0;
}

struct Seg3d {
    Eigen::Vector3d a;
    Eigen::Vector3d b;
};

double pointToSegDistSq(const Eigen::Vector3d& p, const Seg3d& s) noexcept
{
    const Eigen::Vector3d ab = s.b - s.a;
    const double lenSq = ab.squaredNorm();
    if (lenSq <= 1e-18) return (p - s.a).squaredNorm();
    const double t = std::clamp((p - s.a).dot(ab) / lenSq, 0.0, 1.0);
    return (p - (s.a + t * ab)).squaredNorm();
}

struct CellKey3 {
    int64_t x = 0, y = 0, z = 0;
    bool operator==(const CellKey3& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};

struct CellKey3Hash {
    size_t operator()(const CellKey3& k) const noexcept
    {
        uint64_t h = static_cast<uint64_t>(k.x) * 73856093ULL
                   ^ static_cast<uint64_t>(k.y) * 19349663ULL
                   ^ static_cast<uint64_t>(k.z) * 83492791ULL;
        h ^= (h >> 33);
        h *= 0xff51afd7ed558ccdULL;
        return static_cast<size_t>(h ^ (h >> 33));
    }
};

class CreaseCurveIndex {
public:
    explicit CreaseCurveIndex(double cellSizeMm = 2.5) : m_invCell(1.0 / std::max(cellSizeMm, 0.25)) {}

    void addSegment(const Eigen::Vector3d& a, const Eigen::Vector3d& b, double padMm = 0.25)
    {
        const uint32_t idx = static_cast<uint32_t>(m_segs.size());
        m_segs.push_back({a, b});
        const Eigen::Vector3d mn = a.cwiseMin(b) - Eigen::Vector3d::Constant(padMm);
        const Eigen::Vector3d mx = a.cwiseMax(b) + Eigen::Vector3d::Constant(padMm);
        const int64_t x0 = cell(mn.x()), x1 = cell(mx.x());
        const int64_t y0 = cell(mn.y()), y1 = cell(mx.y());
        const int64_t z0 = cell(mn.z()), z1 = cell(mx.z());
        for (int64_t ix = x0; ix <= x1; ++ix) {
            for (int64_t iy = y0; iy <= y1; ++iy) {
                for (int64_t iz = z0; iz <= z1; ++iz) {
                    m_grid[{ix, iy, iz}].push_back(idx);
                }
            }
        }
    }

    bool empty() const noexcept { return m_segs.empty(); }

    bool isNearCrease(const Eigen::Vector3d& p, double tolMm) const
    {
        if (m_segs.empty()) return false;
        const auto it = m_grid.find({cell(p.x()), cell(p.y()), cell(p.z())});
        if (it == m_grid.end()) return false;
        const double tolSq = tolMm * tolMm;
        for (uint32_t idx : it->second) {
            if (pointToSegDistSq(p, m_segs[idx]) <= tolSq) return true;
        }
        return false;
    }

private:
    int64_t cell(double v) const noexcept { return static_cast<int64_t>(std::floor(v * m_invCell)); }
    double m_invCell = 0.4;
    std::vector<Seg3d> m_segs;
    std::unordered_map<CellKey3, std::vector<uint32_t>, CellKey3Hash> m_grid;
};

CreaseCurveIndex buildCreaseCurveIndex(const SubDCore::SubDCage& cage,
                                       const SubDCore::OpenSubdivEvaluator& evaluator)
{
    CreaseCurveIndex index(2.5);
    if (cage.edgeCreases().empty()) return index;

    std::unordered_set<uint64_t> sampledEdges;
    sampledEdges.reserve(cage.edgeCreases().size() * 2ULL + 16ULL);
    const auto& V = cage.vertices();

    for (int f = 0; f < static_cast<int>(cage.faceCount()); ++f) {
        const auto& fv = cage.faces()[static_cast<size_t>(f)];
        const size_t fn = fv.size();
        for (size_t e = 0; e < fn; ++e) {
            const int va = fv[e];
            const int vb = fv[(e + 1) % fn];
            if (cage.edgeCrease(va, vb) <= 0.0) continue;
            const uint64_t ek = SubDCore::SubDCage::makeEdgeKey(va, vb);
            if (!sampledEdges.insert(ek).second) continue;

            if (fn == 4ULL && evaluator.isInitialized()) {
                std::vector<std::pair<double, double>> uvs;
                uvs.reserve(9);
                constexpr double kEps = 1e-5;
                for (int k = 0; k <= 8; ++k) {
                    const double t = static_cast<double>(k) / 8.0;
                    if (e == 0) uvs.emplace_back(std::clamp(t, kEps, 1.0 - kEps), kEps);
                    else if (e == 1) uvs.emplace_back(1.0 - kEps, std::clamp(t, kEps, 1.0 - kEps));
                    else if (e == 2) uvs.emplace_back(std::clamp(1.0 - t, kEps, 1.0 - kEps), 1.0 - kEps);
                    else uvs.emplace_back(kEps, std::clamp(1.0 - t, kEps, 1.0 - kEps));
                }
                std::vector<SubDCore::LimitSample> samples;
                if (evaluator.evaluateBfrFaceBatch(f, uvs, samples, false) && samples.size() == 9ULL) {
                    for (size_t k = 0; k + 1 < samples.size(); ++k) {
                        index.addSegment(samples[k].pos, samples[k + 1].pos, 0.25);
                    }
                    continue;
                }
            }
            index.addSegment(V[static_cast<size_t>(va)], V[static_cast<size_t>(vb)], 0.25);
        }
    }
    return index;
}

} // namespace

SurfaceDeviationStats SurfaceBRepOps::measureDeviationVsLimit(
    const TopoDS_Shape& brepShape,
    const SubDCore::OpenSubdivEvaluator& evaluator,
    int samplesPerFaceAxis)
{
    SurfaceDeviationStats stats;
    if (brepShape.IsNull() || !evaluator.isInitialized()) {
        stats.errorMessage = "Null B-Rep shape or uninitialized evaluator.";
        return stats;
    }
    samplesPerFaceAxis = std::max(2, samplesPerFaceAxis);

    struct FaceCache {
        Handle(ShapeAnalysis_Surface) sas;
        double uMin = 0.0, uMax = 1.0, vMin = 0.0, vMax = 1.0;
        Bnd_Box box;
    };

    std::vector<FaceCache> faces;
    for (TopExp_Explorer exp(brepShape, TopAbs_FACE); exp.More(); exp.Next()) {
        const TopoDS_Face f = TopoDS::Face(exp.Current());
        TopLoc_Location loc;
        Handle(Geom_Surface) surf = BRep_Tool::Surface(f, loc);
        if (surf.IsNull()) continue;
        if (!loc.IsIdentity()) {
            surf = Handle(Geom_Surface)::DownCast(surf->Transformed(loc.Transformation()));
            if (surf.IsNull()) continue;
        }
        FaceCache fc;
        fc.sas = new ShapeAnalysis_Surface(surf);
        BRepTools::UVBounds(f, fc.uMin, fc.uMax, fc.vMin, fc.vMax);
        BRepBndLib::Add(f, fc.box, Standard_False);
        fc.box.Enlarge(0.5);
        faces.push_back(std::move(fc));
    }
    if (faces.empty()) {
        stats.errorMessage = "B-Rep shape contains no faces.";
        return stats;
    }

    const int nBase = evaluator.numBaseFaces();
    std::vector<std::vector<std::pair<double, double>>> faceUvs(static_cast<size_t>(nBase));
    for (int bf = 0; bf < nBase; ++bf) {
        auto& uvs = faceUvs[static_cast<size_t>(bf)];
        uvs.reserve(static_cast<size_t>(samplesPerFaceAxis * samplesPerFaceAxis + 12));
        for (int iu = 0; iu < samplesPerFaceAxis; ++iu) {
            const double u = (static_cast<double>(iu) + 0.5) / static_cast<double>(samplesPerFaceAxis);
            for (int iv = 0; iv < samplesPerFaceAxis; ++iv) {
                const double v = (static_cast<double>(iv) + 0.5) / static_cast<double>(samplesPerFaceAxis);
                uvs.emplace_back(u, v);
            }
        }
    }

    // ALWAYS sample deep inside every irregular (EV/crease) endcap subpatch so EV deviations cannot be missed!
    std::vector<SubDCore::BSplinePatchData> patches;
    if (evaluator.extractBSplinePatches(patches)) {
        for (const auto& pd : patches) {
            if (pd.isRegular || pd.nonQuadRoot || pd.baseFaceId < 0 || pd.baseFaceId >= nBase) continue;
            const double sc = 1.0 / static_cast<double>(1 << pd.depth);
            auto& uvs = faceUvs[static_cast<size_t>(pd.baseFaceId)];
            uvs.emplace_back((static_cast<double>(pd.uIndex) + 0.25) * sc,
                             (static_cast<double>(pd.vIndex) + 0.25) * sc);
            uvs.emplace_back((static_cast<double>(pd.uIndex) + 0.50) * sc,
                             (static_cast<double>(pd.vIndex) + 0.50) * sc);
            uvs.emplace_back((static_cast<double>(pd.uIndex) + 0.75) * sc,
                             (static_cast<double>(pd.vIndex) + 0.75) * sc);
        }
    }

    double sumSq = 0.0;
    double sumAbs = 0.0;
    for (int bf = 0; bf < nBase; ++bf) {
        const auto& uvs = faceUvs[static_cast<size_t>(bf)];
        std::vector<SubDCore::LimitSample> samples;
        if (!evaluator.evaluateBfrFaceBatch(bf, uvs, samples, false)) continue;
        const size_t baseGridCount = static_cast<size_t>(samplesPerFaceAxis * samplesPerFaceAxis);
        for (size_t si = 0; si < samples.size(); ++si) {
            const auto& ls = samples[si];
            const gp_Pnt q(ls.pos.x(), ls.pos.y(), ls.pos.z());
            double bestDist = std::numeric_limits<double>::infinity();
            for (const auto& fc : faces) {
                if (fc.box.IsOut(q)) continue;
                const gp_Pnt2d uv = fc.sas->ValueOfUV(q, 1e-6);
                const double cu = std::clamp(uv.X(), fc.uMin, fc.uMax);
                const double cv = std::clamp(uv.Y(), fc.vMin, fc.vMax);
                const double d = q.Distance(fc.sas->Value(cu, cv));
                if (d < bestDist) bestDist = d;
            }
            if (!std::isfinite(bestDist)) {
                for (const auto& fc : faces) {
                    const gp_Pnt2d uv = fc.sas->ValueOfUV(q, 1e-6);
                    const double cu = std::clamp(uv.X(), fc.uMin, fc.uMax);
                    const double cv = std::clamp(uv.Y(), fc.vMin, fc.vMax);
                    bestDist = std::min(bestDist, q.Distance(fc.sas->Value(cu, cv)));
                }
            }
            if (std::isfinite(bestDist)) {
                stats.sampleCount++;
                if (bestDist > stats.maxDeviationMm) {
                    stats.maxDeviationMm = bestDist;
                    std::ostringstream oss;
                    oss << "bf=" << bf << " uv=(" << uvs[si].first << "," << uvs[si].second
                        << ") ev=" << (si >= baseGridCount ? 1 : 0)
                        << " d=" << bestDist << "mm p=(" << ls.pos.x() << "," << ls.pos.y() << "," << ls.pos.z() << ")";
                    stats.worstDevDiag = oss.str();
                }
                sumSq += bestDist * bestDist;
                sumAbs += bestDist;
            }
        }
    }

    if (stats.sampleCount == 0) {
        stats.errorMessage = "No valid limit samples could be evaluated.";
        return stats;
    }
    stats.rmsDeviationMm = std::sqrt(sumSq / static_cast<double>(stats.sampleCount));
    stats.meanDeviationMm = sumAbs / static_cast<double>(stats.sampleCount);
    stats.ok = true;
    return stats;
}

ContinuityAngleStats SurfaceBRepOps::measureEdgeContinuityG1(
    const TopoDS_Shape& brepShape,
    const SubDCore::SubDCage& cage,
    const SubDCore::OpenSubdivEvaluator& evaluator,
    double sharpCreaseAngleDeg)
{
    ContinuityAngleStats stats;
    if (brepShape.IsNull()) {
        stats.errorMessage = "Null B-Rep shape.";
        return stats;
    }

    const bool useTopologyCreases = !cage.empty();
    const CreaseCurveIndex creaseIndex = useTopologyCreases
        ? buildCreaseCurveIndex(cage, evaluator)
        : CreaseCurveIndex();

    const auto valences = cage.computeVertexValences();
    const auto isBdy = cage.computeBoundaryVertexMask();
    std::vector<Eigen::Vector3d> evLimitPositions;
    std::vector<bool> evRecorded(cage.vertexCount(), false);
    for (int f = 0; f < static_cast<int>(cage.faceCount()); ++f) {
        const auto& fv = cage.faces()[static_cast<size_t>(f)];
        if (fv.size() != 4ULL) continue;
        static constexpr double kCornerU[4] = {0.0, 1.0, 1.0, 0.0};
        static constexpr double kCornerV[4] = {0.0, 0.0, 1.0, 1.0};
        for (int k = 0; k < 4; ++k) {
            const int vi = fv[static_cast<size_t>(k)];
            if (evRecorded[static_cast<size_t>(vi)]) continue;
            const bool isEv = isBdy[static_cast<size_t>(vi)]
                ? (valences[static_cast<size_t>(vi)] >= 4)
                : (valences[static_cast<size_t>(vi)] != 4);
            if (!isEv) continue;
            SubDCore::LimitSample ls;
            if (evaluator.isInitialized() && evaluator.evaluateBfrFace(f, kCornerU[k], kCornerV[k], ls, false)) {
                evLimitPositions.push_back(ls.pos);
            } else {
                evLimitPositions.push_back(cage.vertices()[static_cast<size_t>(vi)]);
            }
            evRecorded[static_cast<size_t>(vi)] = true;
        }
    }

    TopTools_IndexedDataMapOfShapeListOfShape edgeToFaces;
    TopExp::MapShapesAndAncestors(brepShape, TopAbs_EDGE, TopAbs_FACE, edgeToFaces);

    double sumSmooth = 0.0;
    double sumEv = 0.0;
    for (int i = 1; i <= edgeToFaces.Extent(); ++i) {
        const TopoDS_Edge edge = TopoDS::Edge(edgeToFaces.FindKey(i));
        if (BRep_Tool::Degenerated(edge)) continue;
        const TopTools_ListOfShape& fl = edgeToFaces.FindFromIndex(i);
        if (fl.Extent() != 2) continue;

        const TopoDS_Face f1 = TopoDS::Face(fl.First());
        const TopoDS_Face f2 = TopoDS::Face(fl.Last());
        const double ang = edgeMaxDihedralAngleDeg(edge, f1, f2);
        if (ang < 0.0) continue;

        stats.sharedEdgeCount++;

        bool isIntentionalCrease = false;
        if (useTopologyCreases) {
            if (!creaseIndex.empty()) {
                Eigen::Vector3d p25, p50, p75;
                if (sampleEdgePointOnFace(edge, f1, 0.25, p25) &&
                    sampleEdgePointOnFace(edge, f1, 0.50, p50) &&
                    sampleEdgePointOnFace(edge, f1, 0.75, p75)) {
                    constexpr double kCreaseMatchTolMm = 0.12;
                    isIntentionalCrease = creaseIndex.isNearCrease(p25, kCreaseMatchTolMm) &&
                                          creaseIndex.isNearCrease(p50, kCreaseMatchTolMm) &&
                                          creaseIndex.isNearCrease(p75, kCreaseMatchTolMm);
                }
            }
        } else {
            isIntentionalCrease = (ang >= sharpCreaseAngleDeg);
        }

        if (isIntentionalCrease) {
            stats.sharpCreaseEdgeCount++;
            continue;
        }

        stats.smoothEdgeCount++;
        const bool isNewWorstSmooth = (ang > stats.maxSmoothG1AngleDeg);
        stats.maxSmoothG1AngleDeg = std::max(stats.maxSmoothG1AngleDeg, ang);
        sumSmooth += ang;

        TopoDS_Vertex vFirst, vLast;
        TopExp::Vertices(edge, vFirst, vLast);
        const gp_Pnt pA = BRep_Tool::Pnt(vFirst);
        const gp_Pnt pB = BRep_Tool::Pnt(vLast);
        const Eigen::Vector3d eA(pA.X(), pA.Y(), pA.Z());
        const Eigen::Vector3d eB(pB.X(), pB.Y(), pB.Z());
        bool touchesEv = false;
        for (const auto& evP : evLimitPositions) {
            if ((eA - evP).norm() < 0.08 || (eB - evP).norm() < 0.08) {
                touchesEv = true;
                break;
            }
        }
        if (isNewWorstSmooth) {
            const bool aOnCrease = creaseIndex.isNearCrease(eA, 0.15);
            const bool bOnCrease = creaseIndex.isNearCrease(eB, 0.15);
            std::ostringstream oss;
            oss << "ang=" << ang << "deg len=" << (eB - eA).norm()
                << "mm ev=" << (touchesEv ? 1 : 0)
                << " dart=" << ((aOnCrease || bOnCrease) ? 1 : 0)
                << " pA=(" << eA.x() << "," << eA.y() << "," << eA.z() << ")"
                << " pB=(" << eB.x() << "," << eB.y() << "," << eB.z() << ")";
            stats.worstSmoothEdgeDiag = oss.str();
        }
        if (touchesEv) {
            stats.evSmoothEdgeCount++;
            stats.maxEvG1AngleDeg = std::max(stats.maxEvG1AngleDeg, ang);
            sumEv += ang;
        }
    }

    if (stats.smoothEdgeCount > 0) stats.meanSmoothG1AngleDeg = sumSmooth / static_cast<double>(stats.smoothEdgeCount);
    if (stats.evSmoothEdgeCount > 0) stats.meanEvG1AngleDeg = sumEv / static_cast<double>(stats.evSmoothEdgeCount);
    stats.ok = (stats.sharedEdgeCount > 0);
    return stats;
}

} // namespace TubeCAD::SurfaceBRep
