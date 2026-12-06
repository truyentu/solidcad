// libs/TubeCAD.Model/src/Sketch/SketchHostSupport.cpp
#include <TubeCAD/Model/Sketch/SketchHostSupport.h>

#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <BRepGProp_Face.hxx>
#include <BRepTools.hxx>
#include <Eigen/Core>
#include <Eigen/Geometry>
#include <GProp_GProps.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopoDS.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model {

namespace {

Eigen::Vector3d safeUnitVec(double x, double y, double z, const Eigen::Vector3d& fallback)
{
    const Eigen::Vector3d v(x, y, z);
    return (v.allFinite() && v.norm() > 1e-12) ? v.normalized() : fallback;
}

Eigen::Vector3d fallbackOrthoUnit(const Eigen::Vector3d& unitN)
{
    const Eigen::Vector3d seed = (std::abs(unitN.x()) < 0.9)
        ? Eigen::Vector3d::UnitX()
        : Eigen::Vector3d::UnitY();
    return (seed - unitN * seed.dot(unitN)).normalized();
}

} // namespace

bool SketchHostSupportOps::extractPlanarFaceCenterAndNormal(
    const TopoDS_Face& face,
    Geometry::Point3& outCenter,
    Geometry::Vector3& outOutwardNormal)
{
    if (face.IsNull()) return false;
    try {
        BRepAdaptor_Surface surf(face);
        const GeomAbs_SurfaceType st = surf.GetType();
        if (st != GeomAbs_Plane && st != GeomAbs_BSplineSurface && st != GeomAbs_BezierSurface) {
            return false;
        }

        GProp_GProps props;
        BRepGProp::SurfaceProperties(face, props);
        if (!std::isfinite(props.Mass()) || props.Mass() <= 1e-12) return false;

        const gp_Pnt rawC = props.CentreOfMass();
        Eigen::Vector3d c(rawC.X(), rawC.Y(), rawC.Z());

        if (st == GeomAbs_Plane) {
            gp_Dir nDir = surf.Plane().Axis().Direction();
            if (face.Orientation() == TopAbs_REVERSED) nDir.Reverse();
            const Eigen::Vector3d n(nDir.X(), nDir.Y(), nDir.Z());
            const gp_Pnt plnLoc = surf.Plane().Location();
            const Eigen::Vector3d loc(plnLoc.X(), plnLoc.Y(), plnLoc.Z());
            c -= n * (c - loc).dot(n);
            outCenter = Geometry::Point3(c.x(), c.y(), c.z());
            outOutwardNormal = Geometry::Vector3(n.x(), n.y(), n.z());
            return true;
        }

        // Accept planar BSpline/Bezier faces (e.g. SubDFlatPad <= 0.01 mm) via 5x5 flatness & normal audit
        Standard_Real u0 = 0.0, u1 = 0.0, v0 = 0.0, v1 = 0.0;
        BRepTools::UVBounds(face, u0, u1, v0, v1);
        if (!std::isfinite(u0) || !std::isfinite(u1) || !std::isfinite(v0) || !std::isfinite(v1) ||
            (u1 - u0) <= 1e-9 || (v1 - v0) <= 1e-9) {
            return false;
        }
        BRepGProp_Face propFace(face);
        Eigen::Vector3d meanP = Eigen::Vector3d::Zero();
        Eigen::Vector3d sumN = Eigen::Vector3d::Zero();
        std::vector<Eigen::Vector3d> pts;
        std::vector<Eigen::Vector3d> norms;
        pts.reserve(25);
        norms.reserve(25);
        for (int iu = 0; iu <= 4; ++iu) {
            const double u = u0 + (u1 - u0) * (static_cast<double>(iu) / 4.0);
            for (int iv = 0; iv <= 4; ++iv) {
                const double v = v0 + (v1 - v0) * (static_cast<double>(iv) / 4.0);
                gp_Pnt p;
                gp_Vec nv;
                propFace.Normal(u, v, p, nv);
                const Eigen::Vector3d n(nv.X(), nv.Y(), nv.Z());
                if (!n.allFinite() || n.norm() <= 1e-12) continue;
                const Eigen::Vector3d pt(p.X(), p.Y(), p.Z());
                const Eigen::Vector3d un = n.normalized();
                pts.push_back(pt);
                norms.push_back(un);
                meanP += pt;
                sumN += un;
            }
        }
        if (pts.size() < 9 || !sumN.allFinite() || sumN.norm() <= 1e-9) return false;
        meanP /= static_cast<double>(pts.size());
        const Eigen::Vector3d avgN = sumN.normalized();
        for (size_t i = 0; i < pts.size(); ++i) {
            if (norms[i].dot(avgN) < 0.998) return false;
            if (std::abs((pts[i] - meanP).dot(avgN)) > 0.015) return false;
        }
        c -= avgN * (c - meanP).dot(avgN);
        outCenter = Geometry::Point3(c.x(), c.y(), c.z());
        outOutwardNormal = Geometry::Vector3(avgN.x(), avgN.y(), avgN.z());
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

Geometry::Plane SketchHostSupportOps::transportPlaneFrame(
    const Geometry::Point3& newAnchorWorld,
    const Geometry::Vector3& newNormalWorld,
    const std::array<double, 3>& refNormalWorld,
    const std::array<double, 3>& refUAxisWorld,
    const std::array<double, 2>& originOffsetLocal2D)
{
    const Eigen::Vector3d nNew = safeUnitVec(
        newNormalWorld.x(), newNormalWorld.y(), newNormalWorld.z(), Eigen::Vector3d::UnitZ());
    const Eigen::Vector3d nRef = safeUnitVec(
        refNormalWorld[0], refNormalWorld[1], refNormalWorld[2], nNew);
    Eigen::Vector3d uRef = safeUnitVec(
        refUAxisWorld[0], refUAxisWorld[1], refUAxisWorld[2], fallbackOrthoUnit(nRef));
    uRef -= nRef * uRef.dot(nRef);
    uRef = (uRef.norm() > 1e-9) ? uRef.normalized() : fallbackOrthoUnit(nRef);

    // Shortest-arc Rodrigues rotation R(nRef -> nNew) prevents 90° singularity and 180° U-axis flips
    const double c = std::clamp(nRef.dot(nNew), -1.0, 1.0);
    Eigen::Vector3d uTrans = uRef;
    if (c <= -1.0 + 1e-6) {
        uTrans = -uRef;
    } else if (c < 1.0 - 1e-10) {
        const Eigen::Vector3d axis = nRef.cross(nNew);
        uTrans = uRef * c + axis.cross(uRef) + axis * (axis.dot(uRef) / (1.0 + c));
    }

    uTrans -= nNew * uTrans.dot(nNew);
    const Eigen::Vector3d uNew = (uTrans.norm() > 1e-9) ? uTrans.normalized() : fallbackOrthoUnit(nNew);
    const Eigen::Vector3d vNew = nNew.cross(uNew).normalized();

    const Eigen::Vector3d anchor(newAnchorWorld.x(), newAnchorWorld.y(), newAnchorWorld.z());
    const Eigen::Vector3d oNew = anchor + originOffsetLocal2D[0] * uNew + originOffsetLocal2D[1] * vNew;

    return Geometry::Plane(
        Geometry::Point3(oNew.x(), oNew.y(), oNew.z()),
        Geometry::Vector3(nNew.x(), nNew.y(), nNew.z()),
        Geometry::Vector3(uNew.x(), uNew.y(), uNew.z()));
}

SketchHostSupport SketchHostSupportOps::buildReferencePlaneSupport(
    int referencePlaneId,
    const Geometry::Plane& refPlaneGeom,
    const Geometry::Plane& currentSketchPlane,
    bool preserveExistingOffset,
    bool flipNormal,
    Geometry::Plane& outInitialPlane)
{
    SketchHostSupport sup;
    sup.kind = SketchHostKind::ReferencePlane;
    sup.referencePlaneId = referencePlaneId;
    sup.flipNormal = flipNormal;

    const Eigen::Vector3d nBase = safeUnitVec(
        refPlaneGeom.normal().x(), refPlaneGeom.normal().y(), refPlaneGeom.normal().z(), Eigen::Vector3d::UnitZ());
    const Eigen::Vector3d nEff = flipNormal ? -nBase : nBase;

    const Eigen::Vector3d xBase = safeUnitVec(
        refPlaneGeom.xAxis().x(), refPlaneGeom.xAxis().y(), refPlaneGeom.xAxis().z(), fallbackOrthoUnit(nBase));
    Eigen::Vector3d uEff = flipNormal ? -xBase : xBase;

    const Eigen::Vector3d curN = safeUnitVec(
        currentSketchPlane.normal().x(), currentSketchPlane.normal().y(), currentSketchPlane.normal().z(), nEff);
    if (preserveExistingOffset && curN.dot(nEff) > 0.9999) {
        const Eigen::Vector3d curU = safeUnitVec(
            currentSketchPlane.xAxis().x(), currentSketchPlane.xAxis().y(), currentSketchPlane.xAxis().z(), uEff);
        uEff = (curU - nEff * curU.dot(nEff)).normalized();
        const Eigen::Vector3d vEff = nEff.cross(uEff).normalized();
        const Eigen::Vector3d delta(
            currentSketchPlane.origin().x() - refPlaneGeom.origin().x(),
            currentSketchPlane.origin().y() - refPlaneGeom.origin().y(),
            currentSketchPlane.origin().z() - refPlaneGeom.origin().z());
        sup.originOffsetLocal2D = {delta.dot(uEff), delta.dot(vEff)};
    }

    sup.refNormalWorld = {nEff.x(), nEff.y(), nEff.z()};
    sup.refUAxisWorld = {uEff.x(), uEff.y(), uEff.z()};
    outInitialPlane = transportPlaneFrame(
        refPlaneGeom.origin(),
        Geometry::Vector3(nEff.x(), nEff.y(), nEff.z()),
        sup.refNormalWorld,
        sup.refUAxisWorld,
        sup.originOffsetLocal2D);
    return sup;
}

bool SketchHostSupportOps::buildSolidFaceSupport(
    int hostFeatureId,
    const TopoRef& faceRef,
    const TopoDS_Face& resolvedFace,
    const Geometry::Plane& currentSketchPlane,
    bool preserveExistingFrameIfAligned,
    bool flipNormal,
    SketchHostSupport& outSupport,
    Geometry::Plane& outInitialPlane)
{
    Geometry::Point3 faceCenter;
    Geometry::Vector3 faceNormal;
    if (!extractPlanarFaceCenterAndNormal(resolvedFace, faceCenter, faceNormal)) return false;

    const Eigen::Vector3d nFace(faceNormal.x(), faceNormal.y(), faceNormal.z());
    const Eigen::Vector3d nEff = (flipNormal ? -nFace : nFace).normalized();

    const gp_Pln gpDefault(gp_Pnt(faceCenter.x(), faceCenter.y(), faceCenter.z()),
                           gp_Dir(nFace.x(), nFace.y(), nFace.z()));
    const gp_Dir gpX = gpDefault.XAxis().Direction();
    Eigen::Vector3d uEff = flipNormal
        ? Eigen::Vector3d(-gpX.X(), -gpX.Y(), -gpX.Z())
        : Eigen::Vector3d(gpX.X(), gpX.Y(), gpX.Z());

    std::array<double, 2> offset2D = {0.0, 0.0};
    const Eigen::Vector3d curN = safeUnitVec(
        currentSketchPlane.normal().x(), currentSketchPlane.normal().y(), currentSketchPlane.normal().z(), nEff);
    if (preserveExistingFrameIfAligned && curN.dot(nEff) > 0.9999) {
        Eigen::Vector3d curU = safeUnitVec(
            currentSketchPlane.xAxis().x(), currentSketchPlane.xAxis().y(), currentSketchPlane.xAxis().z(), uEff);
        curU -= nEff * curU.dot(nEff);
        if (curU.norm() > 1e-9) uEff = curU.normalized();
        const Eigen::Vector3d vEff = nEff.cross(uEff).normalized();
        const Eigen::Vector3d delta(
            currentSketchPlane.origin().x() - faceCenter.x(),
            currentSketchPlane.origin().y() - faceCenter.y(),
            currentSketchPlane.origin().z() - faceCenter.z());
        offset2D = {delta.dot(uEff), delta.dot(vEff)};
    }

    outSupport = SketchHostSupport{};
    outSupport.kind = SketchHostKind::SolidFace;
    outSupport.hostFeatureId = hostFeatureId;
    outSupport.faceRef = faceRef;
    outSupport.flipNormal = flipNormal;
    outSupport.refNormalWorld = {nEff.x(), nEff.y(), nEff.z()};
    outSupport.refUAxisWorld = {uEff.x(), uEff.y(), uEff.z()};
    outSupport.originOffsetLocal2D = offset2D;

    outInitialPlane = transportPlaneFrame(
        faceCenter,
        Geometry::Vector3(nEff.x(), nEff.y(), nEff.z()),
        outSupport.refNormalWorld,
        outSupport.refUAxisWorld,
        outSupport.originOffsetLocal2D);
    return true;
}

TopoResolveResult SketchHostSupportOps::evaluateHostPlane(
    const SketchHostSupport& support,
    const PartDocument* doc,
    Geometry::Plane& outPlane)
{
    TopoResolveResult res;
    if (support.kind == SketchHostKind::FreePlane) {
        res.state = TopoRefState::Valid;
        return res;
    }
    if (!doc) {
        res.state = TopoRefState::StaleMissingRef;
        res.diagnostic = QStringLiteral("WARN_MISSING_TOPOREF: Sketch has no attached PartDocument.");
        return res;
    }

    if (support.kind == SketchHostKind::ReferencePlane) {
        const ReferencePlane* rp = doc->referencePlane(support.referencePlaneId);
        if (!rp) {
            res.state = TopoRefState::StaleMissingRef;
            res.diagnostic = QStringLiteral("WARN_MISSING_TOPOREF: Host ReferencePlane %1 no longer exists.")
                .arg(support.referencePlaneId);
            return res;
        }
        const Geometry::Vector3 nEff = support.flipNormal
            ? (rp->plane.normal() * -1.0)
            : rp->plane.normal();
        outPlane = transportPlaneFrame(
            rp->plane.origin(),
            nEff,
            support.refNormalWorld,
            support.refUAxisWorld,
            support.originOffsetLocal2D);
        res.state = TopoRefState::Valid;
        return res;
    }

    const IFeature* hostFeat = doc->feature(support.hostFeatureId);
    if (!hostFeat || hostFeat->isSuppressed() || doc->isFeatureRolledBack(support.hostFeatureId) ||
        !hostFeat->hasShape()) {
        res.state = TopoRefState::StaleMissingRef;
        res.diagnostic = QStringLiteral("WARN_MISSING_TOPOREF: Host solid feature %1 has no active shape.")
            .arg(support.hostFeatureId);
        return res;
    }

    res = TopoRefResolver::resolveFace(
        support.faceRef, hostFeat->shape(), support.hostFeatureId, hostFeat->shapeHistory());
    if (!res.isValid()) return res;

    Geometry::Point3 faceCenter;
    Geometry::Vector3 faceOutwardNormal;
    if (!extractPlanarFaceCenterAndNormal(TopoDS::Face(res.shape), faceCenter, faceOutwardNormal)) {
        res.state = TopoRefState::StaleMissingRef;
        res.diagnostic = QStringLiteral("WARN_MISSING_TOPOREF: Resolved host face is no longer planar.");
        return res;
    }

    const Geometry::Vector3 nEff = support.flipNormal
        ? (faceOutwardNormal * -1.0)
        : faceOutwardNormal;
    outPlane = transportPlaneFrame(
        faceCenter,
        nEff,
        support.refNormalWorld,
        support.refUAxisWorld,
        support.originOffsetLocal2D);
    return res;
}

} // namespace TubeCAD::Model
