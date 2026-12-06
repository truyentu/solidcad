// libs/TubeCAD.Model/src/Features/HoleWizardHostOps.cpp
// Layer 2 ISO 273 table & TopoRef v2 face/2-edge/2D-sketch hole hosting (0% VTK/QtGui).
#include <TubeCAD/Model/Features/HoleWizardHostOps.h>

#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchHostSupport.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRep_Tool.hxx>
#include <GeomAbs_CurveType.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace TubeCAD::Model {

namespace {

struct Iso273Row {
    const char* name;
    double closeMm;
    double normalMm;
    double looseMm;
};

constexpr Iso273Row kIso273Table[] = {
    {"M5",   5.3,  5.5,  5.8},
    {"M6",   6.4,  6.6,  7.0},
    {"M8",   8.4,  9.0, 10.0},
    {"M10", 10.5, 11.0, 12.0},
    {"M12", 13.0, 13.5, 14.5},
    {"M14", 15.0, 15.5, 16.5},
    {"M16", 17.0, 17.5, 18.5},
    {"M20", 21.0, 22.0, 24.0}
};

bool projectLinearEdgeToPlane2D(
    const TopoDS_Edge& edge,
    const Geometry::Plane& hostPlane,
    Eigen::Vector2d& outP,
    Eigen::Vector2d& outDir)
{
    if (edge.IsNull() || BRep_Tool::Degenerated(edge)) return false;
    try {
        BRepAdaptor_Curve curve(edge);
        const double u0 = curve.FirstParameter();
        const double u1 = curve.LastParameter();
        if (!std::isfinite(u0) || !std::isfinite(u1) || std::abs(u1 - u0) <= 1e-9) return false;
        const gp_Pnt a = curve.Value(u0);
        const gp_Pnt b = curve.Value(u1);
        const auto [au, av] = hostPlane.toLocal2D(Geometry::Point3(a.X(), a.Y(), a.Z()));
        const auto [bu, bv] = hostPlane.toLocal2D(Geometry::Point3(b.X(), b.Y(), b.Z()));
        const Eigen::Vector2d pa(au, av), pb(bu, bv);
        const Eigen::Vector2d d = pb - pa;
        if (d.norm() <= 1e-6) return false;
        outP = 0.5 * (pa + pb);
        outDir = d.normalized();
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

Eigen::Vector2d inwardNormal2D(const Eigen::Vector2d& ptOnLine, const Eigen::Vector2d& unitDir)
{
    Eigen::Vector2d n(-unitDir.y(), unitDir.x());
    // Host plane origin (0,0) is the face centroid; orient inward normal toward (0,0).
    if ((-ptOnLine).dot(n) < 0.0) n = -n;
    return n;
}

} // namespace

double HoleWizardHostOps::iso273ClearanceDiameterMm(const QString& boltSize, HoleClearanceFit fit)
{
    const QString key = boltSize.trimmed().toUpper();
    for (const auto& r : kIso273Table) {
        if (key == QLatin1String(r.name)) {
            if (fit == HoleClearanceFit::Close) return r.closeMm;
            if (fit == HoleClearanceFit::Loose) return r.looseMm;
            return r.normalMm;
        }
    }
    if (const auto* spec = lookupMetricBoltSpec(boltSize)) return spec->clearanceDiaMm;
    return 11.0;
}

QString HoleWizardHostOps::clearanceFitToString(HoleClearanceFit fit)
{
    switch (fit) {
    case HoleClearanceFit::Close:  return QStringLiteral("Close");
    case HoleClearanceFit::Loose:  return QStringLiteral("Loose");
    case HoleClearanceFit::Normal:
    default:                       return QStringLiteral("Normal");
    }
}

bool HoleWizardHostOps::parseClearanceFit(const QString& text, HoleClearanceFit& out)
{
    if (text.compare(QLatin1String("Close"), Qt::CaseInsensitive) == 0) { out = HoleClearanceFit::Close; return true; }
    if (text.compare(QLatin1String("Normal"), Qt::CaseInsensitive) == 0) { out = HoleClearanceFit::Normal; return true; }
    if (text.compare(QLatin1String("Loose"), Qt::CaseInsensitive) == 0) { out = HoleClearanceFit::Loose; return true; }
    return false;
}

QString HoleWizardHostOps::positionModeToString(HolePositionMode mode)
{
    switch (mode) {
    case HolePositionMode::FaceUV:            return QStringLiteral("FaceUV");
    case HolePositionMode::FaceTwoEdgeOffset: return QStringLiteral("FaceTwoEdgeOffset");
    case HolePositionMode::PositionSketch2D:  return QStringLiteral("PositionSketch2D");
    case HolePositionMode::LegacyWorldPoints:
    default:                                  return QStringLiteral("LegacyWorldPoints");
    }
}

bool HoleWizardHostOps::parsePositionMode(const QString& text, HolePositionMode& out)
{
    if (text == QLatin1String("LegacyWorldPoints")) { out = HolePositionMode::LegacyWorldPoints; return true; }
    if (text == QLatin1String("FaceUV")) { out = HolePositionMode::FaceUV; return true; }
    if (text == QLatin1String("FaceTwoEdgeOffset")) { out = HolePositionMode::FaceTwoEdgeOffset; return true; }
    if (text == QLatin1String("PositionSketch2D")) { out = HolePositionMode::PositionSketch2D; return true; }
    return false;
}

bool HoleWizardHostOps::captureHostSupport(
    const IFeature& targetBody,
    int bodyId,
    const TopoDS_Face& planarFace,
    HoleHostSupport& outSupport,
    Geometry::Plane& outHostPlane)
{
    if (!targetBody.hasShape() || planarFace.IsNull()) return false;
    Geometry::Point3 center;
    Geometry::Vector3 outwardNormal;
    if (!SketchHostSupportOps::extractPlanarFaceCenterAndNormal(planarFace, center, outwardNormal)) {
        return false;
    }

    const TopoRef fRef = TopoRefResolver::captureFaceRef(
        bodyId, targetBody.id(), TopoRole::GenericFace, -1, planarFace, targetBody.shape(), targetBody.shapeHistory());
    if (!fRef.isValidRef()) return false;

    const Eigen::Vector3d n(outwardNormal.x(), outwardNormal.y(), outwardNormal.z());
    const Eigen::Vector3d seed = (std::abs(n.x()) < 0.9) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
    const Eigen::Vector3d u = (seed - n * seed.dot(n)).normalized();

    outSupport = HoleHostSupport{};
    outSupport.hostFaceRef = fRef;
    outSupport.refNormalWorld = {n.x(), n.y(), n.z()};
    outSupport.refUAxisWorld = {u.x(), u.y(), u.z()};
    outSupport.valid = true;

    outHostPlane = Geometry::Plane(
        center,
        outwardNormal,
        Geometry::Vector3(u.x(), u.y(), u.z()));
    return true;
}

bool HoleWizardHostOps::captureEdgeOffsetConstraint(
    const IFeature& targetBody,
    int bodyId,
    const Geometry::Plane& hostPlane,
    const TopoDS_Edge& edge1,
    const TopoDS_Edge& edge2,
    double dist1Mm,
    double dist2Mm,
    HoleEdgeOffsetConstraint& outConstraint,
    QString* errorOut)
{
    if (!targetBody.hasShape() || edge1.IsNull() || edge2.IsNull()) {
        if (errorOut) *errorOut = QStringLiteral("Two valid linear edges are required for 2-Edge Offset.");
        return false;
    }
    Eigen::Vector2d p1, d1, p2, d2;
    if (!projectLinearEdgeToPlane2D(edge1, hostPlane, p1, d1) ||
        !projectLinearEdgeToPlane2D(edge2, hostPlane, p2, d2)) {
        if (errorOut) *errorOut = QStringLiteral("Selected edges could not be projected onto host face.");
        return false;
    }
    const double det = d1.x() * d2.y() - d1.y() * d2.x();
    if (std::abs(det) <= 1e-4) {
        if (errorOut) *errorOut = QStringLiteral("Two reference edges must not be parallel.");
        return false;
    }

    const TopoRef ref1 = SolidEdgeSelector::captureEdgeRef(
        bodyId, targetBody.id(), edge1, targetBody.shape(), targetBody.shapeHistory());
    const TopoRef ref2 = SolidEdgeSelector::captureEdgeRef(
        bodyId, targetBody.id(), edge2, targetBody.shape(), targetBody.shapeHistory());
    if (!ref1.isValidRef() || !ref2.isValidRef()) {
        if (errorOut) *errorOut = QStringLiteral("Failed to capture TopoRef v2 for selected edges.");
        return false;
    }

    outConstraint = HoleEdgeOffsetConstraint{};
    outConstraint.edge1Ref = ref1;
    outConstraint.edge2Ref = ref2;
    outConstraint.dist1Mm = dist1Mm;
    outConstraint.dist2Mm = dist2Mm;
    outConstraint.sign1 = 1;
    outConstraint.sign2 = 1;
    return true;
}

bool HoleWizardHostOps::resolveHostPlane(
    const HoleHostSupport& support,
    const IFeature& targetBody,
    Geometry::Plane& outPlane,
    bool& outDangling,
    QString& outError)
{
    outDangling = false;
    if (!support.valid || !support.hostFaceRef.isValidRef()) {
        outDangling = true;
        outError = QStringLiteral("WARN_DANGLING_TOPOREF: HoleWizard host face reference is not initialized.");
        return false;
    }
    if (!targetBody.hasShape()) {
        outDangling = true;
        outError = QStringLiteral("WARN_DANGLING_TOPOREF: HoleWizard target body has no shape.");
        return false;
    }

    const TopoResolveResult res = TopoRefResolver::resolveFace(
        support.hostFaceRef, targetBody.shape(), targetBody.id(), targetBody.shapeHistory());
    if (!res.isValid() || res.shape.IsNull() || res.shape.ShapeType() != TopAbs_FACE) {
        outDangling = true;
        outError = QStringLiteral("WARN_DANGLING_TOPOREF: HoleWizard host face could not be resolved on target body.");
        return false;
    }

    Geometry::Point3 center;
    Geometry::Vector3 outwardNormal;
    if (!SketchHostSupportOps::extractPlanarFaceCenterAndNormal(TopoDS::Face(res.shape), center, outwardNormal)) {
        outDangling = true;
        outError = QStringLiteral("WARN_DANGLING_TOPOREF: Resolved HoleWizard host face is no longer planar.");
        return false;
    }

    outPlane = SketchHostSupportOps::transportPlaneFrame(
        center, outwardNormal, support.refNormalWorld, support.refUAxisWorld, {0.0, 0.0});
    return true;
}

bool HoleWizardHostOps::resolveTwoEdgeOffsetUV(
    const Geometry::Plane& hostPlane,
    const IFeature& targetBody,
    const HoleEdgeOffsetConstraint& c,
    Eigen::Vector2d& outUV,
    bool& outDangling,
    QString& outError)
{
    outDangling = false;
    if (!c.edge1Ref.isValidRef() || !c.edge2Ref.isValidRef()) {
        outDangling = true;
        outError = QStringLiteral("WARN_DANGLING_TOPOREF: 2-Edge Offset requires two valid edge references.");
        return false;
    }

    const TopoResolveResult r1 = SolidEdgeSelector::resolveEdge(c.edge1Ref, targetBody.shape(), targetBody.shapeHistory());
    const TopoResolveResult r2 = SolidEdgeSelector::resolveEdge(c.edge2Ref, targetBody.shape(), targetBody.shapeHistory());
    if (!r1.isValid() || r1.shape.IsNull() || r1.shape.ShapeType() != TopAbs_EDGE ||
        !r2.isValid() || r2.shape.IsNull() || r2.shape.ShapeType() != TopAbs_EDGE) {
        outDangling = true;
        outError = QStringLiteral("WARN_DANGLING_TOPOREF: Could not resolve one or both reference edges on target body.");
        return false;
    }
    const TopoDS_Edge e1 = TopoDS::Edge(r1.shape);
    const TopoDS_Edge e2 = TopoDS::Edge(r2.shape);

    Eigen::Vector2d p1, d1, p2, d2;
    if (!projectLinearEdgeToPlane2D(e1, hostPlane, p1, d1) ||
        !projectLinearEdgeToPlane2D(e2, hostPlane, p2, d2)) {
        outError = QStringLiteral("Reference edges are degenerate on host face.");
        return false;
    }

    const double det = d1.x() * (-d2.y()) - d1.y() * (-d2.x());
    if (std::abs(det) <= 1e-4) {
        outError = QStringLiteral("Two reference edges must not be parallel.");
        return false;
    }

    const Eigen::Vector2d n1 = inwardNormal2D(p1, d1) * static_cast<double>(c.sign1 >= 0 ? 1 : -1);
    const Eigen::Vector2d n2 = inwardNormal2D(p2, d2) * static_cast<double>(c.sign2 >= 0 ? 1 : -1);
    const Eigen::Vector2d q1 = p1 + n1 * c.dist1Mm;
    const Eigen::Vector2d q2 = p2 + n2 * c.dist2Mm;

    // Solve q1 + s * d1 = q2 + t * d2  =>  s * d1 - t * d2 = q2 - q1
    const Eigen::Vector2d rhs = q2 - q1;
    const double s = (rhs.x() * (-d2.y()) - rhs.y() * (-d2.x())) / det;
    outUV = q1 + s * d1;
    return outUV.allFinite();
}

ResolvedHoleEntries HoleWizardHostOps::resolveLiveEntries(
    HolePositionMode mode,
    const IFeature& targetBody,
    const HoleHostSupport& hostSupport,
    const std::vector<Eigen::Vector2d>& localUVPositions,
    const std::optional<HoleEdgeOffsetConstraint>& twoEdgeOffset,
    const Sketch* positionSketch)
{
    ResolvedHoleEntries out;

    if (mode == HolePositionMode::PositionSketch2D) {
        if (!positionSketch) {
            out.errorMessage = QStringLiteral("HoleWizard Position Sketch is missing.");
            return out;
        }
        if (positionSketch->hostSupportState() != TopoRefState::Valid) {
            out.danglingTopoRef = true;
            out.errorMessage = QStringLiteral("WARN_DANGLING_TOPOREF: HoleWizard position sketch host is unresolved.");
            return out;
        }

        // Collect all non-construction standalone points (not endpoints/centers of non-construction geometry).
        std::unordered_set<int> nonConstGeomPointIds;
        for (const auto* ln : positionSketch->lines()) {
            if (!ln || ln->isConstruction()) continue;
            if (ln->startPoint()) nonConstGeomPointIds.insert(ln->startPoint()->id());
            if (ln->endPoint()) nonConstGeomPointIds.insert(ln->endPoint()->id());
        }
        for (const auto* ci : positionSketch->circles()) {
            if (!ci || ci->isConstruction()) continue;
            if (ci->center()) nonConstGeomPointIds.insert(ci->center()->id());
        }
        for (const auto* ar : positionSketch->arcs()) {
            if (!ar || ar->isConstruction()) continue;
            if (ar->center()) nonConstGeomPointIds.insert(ar->center()->id());
            if (ar->startPoint()) nonConstGeomPointIds.insert(ar->startPoint()->id());
            if (ar->endPoint()) nonConstGeomPointIds.insert(ar->endPoint()->id());
        }

        const auto& pl = positionSketch->plane();
        const auto n = pl.normal().normalized();
        out.hostPlane = pl;
        out.holeAxisIntoBody = Eigen::Vector3d(-n.x(), -n.y(), -n.z());

        for (const auto* pt : positionSketch->points()) {
            if (!pt || pt->isConstruction()) continue;
            if (nonConstGeomPointIds.count(pt->id()) != 0) continue;
            const auto w = pl.toWorld3D(pt->x(), pt->y());
            out.entryPointsWorld.emplace_back(w.x(), w.y(), w.z());
        }
        if (out.entryPointsWorld.empty()) {
            out.errorMessage = QStringLiteral("Position Sketch contains no standalone hole center points.");
            return out;
        }
        out.ok = true;
        return out;
    }

    Geometry::Plane livePlane;
    if (!resolveHostPlane(hostSupport, targetBody, livePlane, out.danglingTopoRef, out.errorMessage)) {
        return out;
    }
    const auto n = livePlane.normal().normalized();
    out.hostPlane = livePlane;
    out.holeAxisIntoBody = Eigen::Vector3d(-n.x(), -n.y(), -n.z());

    if (mode == HolePositionMode::FaceTwoEdgeOffset) {
        if (!twoEdgeOffset.has_value()) {
            out.errorMessage = QStringLiteral("2-Edge Offset constraint is not configured.");
            return out;
        }
        Eigen::Vector2d uv = Eigen::Vector2d::Zero();
        if (!resolveTwoEdgeOffsetUV(livePlane, targetBody, *twoEdgeOffset, uv, out.danglingTopoRef, out.errorMessage)) {
            return out;
        }
        const auto w = livePlane.toWorld3D(uv.x(), uv.y());
        out.entryPointsWorld.emplace_back(w.x(), w.y(), w.z());
        out.ok = true;
        return out;
    }

    // FaceUV mode
    if (localUVPositions.empty()) {
        const auto w = livePlane.toWorld3D(0.0, 0.0);
        out.entryPointsWorld.emplace_back(w.x(), w.y(), w.z());
    } else {
        for (const auto& uv : localUVPositions) {
            if (!uv.allFinite()) continue;
            const auto w = livePlane.toWorld3D(uv.x(), uv.y());
            out.entryPointsWorld.emplace_back(w.x(), w.y(), w.z());
        }
    }
    out.ok = !out.entryPointsWorld.empty();
    if (!out.ok) out.errorMessage = QStringLiteral("HoleWizard has no valid local (u, v) hole positions.");
    return out;
}

} // namespace TubeCAD::Model
