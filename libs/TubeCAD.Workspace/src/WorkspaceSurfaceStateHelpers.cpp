// libs/TubeCAD.Workspace/src/WorkspaceSurfaceStateHelpers.cpp
// Layer 2 Surface/Sub-D undoable state capture/restore/digest & Keep-Out/Target-BVH helpers (ZERO VTK/QtGui).
#include "WorkspaceSurfaceDomainOps.h"
#include "WorkspaceSurfaceWave2Ops.h"

#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/SubDCore/ScanRoiMeshCleaner.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>

#include <Eigen/Geometry>

#include <QCryptographicHash>
#include <QJsonArray>

#include <algorithm>
#include <cmath>
#include <utility>

namespace TubeCAD::Workspace::detail {

namespace {

constexpr double kPi = 3.14159265358979323846;

QJsonArray vec3ToArr(const Eigen::Vector3d& v) { return QJsonArray{v.x(), v.y(), v.z()}; }

Eigen::Vector3d arrToVec3(const QJsonArray& a, const Eigen::Vector3d& fb = Eigen::Vector3d::Zero())
{
    if (a.size() < 3) return fb;
    return {a[0].toDouble(fb.x()), a[1].toDouble(fb.y()), a[2].toDouble(fb.z())};
}

QJsonObject serializeSubDState(const Model::SubDSurfaceFeature& f)
{
    const auto& cage = f.cage();
    QJsonArray verts, faces, groups, creases, eTags, pinned, freePull, koArr;
    for (const auto& v : cage.vertices()) verts.append(vec3ToArr(v));
    for (const auto& fc : cage.faces()) {
        QJsonArray fa;
        for (int vi : fc) fa.append(vi);
        faces.append(fa);
    }
    for (int g : cage.faceBoundaryGroups()) groups.append(g);
    for (const auto& kv : cage.edgeCreases()) {
        const auto ep = SubDCore::SubDCage::unpackEdgeKey(kv.first);
        creases.append(QJsonArray{ep.first, ep.second, kv.second});
    }
    for (const auto& kv : cage.edgeBoundaryTags()) {
        const auto ep = SubDCore::SubDCage::unpackEdgeKey(kv.first);
        eTags.append(QJsonArray{ep.first, ep.second, kv.second});
    }
    for (int vi : cage.pinnedVertices()) pinned.append(vi);
    for (int vi : cage.freePullVertices()) freePull.append(vi);
    for (const auto& kr : f.keepOutRefs()) {
        koArr.append(QJsonObject{{QStringLiteral("src"), kr.sourceObjectId}, {QStringLiteral("lbl"), kr.label},
                                 {QStringLiteral("clr"), kr.minClearanceMm}, {QStringLiteral("en"), kr.enabled}});
    }
    const auto& to = f.thickenOptions();
    const auto& co = f.convertOptions();
    const auto& dc = f.draftCheckConfig();

    QJsonObject o{
        {QStringLiteral("id"), f.id()}, {QStringLiteral("verts"), verts}, {QStringLiteral("faces"), faces},
        {QStringLiteral("groups"), groups}, {QStringLiteral("creases"), creases}, {QStringLiteral("eTags"), eTags},
        {QStringLiteral("pinned"), pinned}, {QStringLiteral("freePull"), freePull},
        {QStringLiteral("keepOuts"), koArr}, {QStringLiteral("thickenOn"), f.thickenEnabled()},
        {QStringLiteral("thickMm"), to.thicknessMm}, {QStringLiteral("inward"), to.inward},
        {QStringLiteral("rim"), static_cast<int>(to.rimProfile)}, {QStringLiteral("moldOff"), to.moldClearanceOffsetMm},
        {QStringLiteral("clampRat"), to.clampWarnRatio}, {QStringLiteral("evenFac"), to.maxEvenFactor},
        {QStringLiteral("tukey"), to.enableTukeyFilter}, {QStringLiteral("siGuard"), to.enableSelfIntersectionGuard},
        {QStringLiteral("flatRim"), to.flatRim}, {QStringLiteral("rimCr"), to.rimCreaseSharpness},
        {QStringLiteral("openShell"), f.keepOpenShell()},
        {QStringLiteral("pack"), static_cast<int>(co.packingMode)}, {QStringLiteral("isoLvl"), co.maxIsolationLevel},
        {QStringLiteral("infSh"), co.useInfSharpPatch}, {QStringLiteral("bdyM"), static_cast<int>(co.boundaryMode)},
        {QStringLiteral("sewTol"), co.sewingToleranceMm}, {QStringLiteral("bfrG1"), co.enableBfrG1Refinement},
        {QStringLiteral("mkSol"), co.makeSolidIfClosed}, {QStringLiteral("evG1"), co.targetEvG1Deg},
        {QStringLiteral("draftOn"), dc.enabled}, {QStringLiteral("draftDir"), vec3ToArr(dc.pullDir)},
        {QStringLiteral("draftDeg"), dc.minDraftDeg}
    };
    if (f.symmetryPlane().has_value()) {
        const auto& sp = *f.symmetryPlane();
        o[QStringLiteral("sym")] = QJsonObject{
            {QStringLiteral("o"), vec3ToArr(sp.origin)}, {QStringLiteral("n"), vec3ToArr(sp.normal)},
            {QStringLiteral("m"), static_cast<int>(sp.mode)}, {QStringLiteral("tol"), sp.weldToleranceMm},
            {QStringLiteral("g1"), sp.lockG1Tangent}, {QStringLiteral("sc"), sp.softClampCenterline}};
    }
    if (f.wheelArchParams().has_value()) {
        const auto& w = *f.wheelArchParams();
        o[QStringLiteral("wa")] = QJsonObject{
            {QStringLiteral("od"), w.tireOdMm}, {QStringLiteral("tw"), w.tireWidthMm},
            {QStringLiteral("b"), w.bumpMm}, {QStringLiteral("r"), w.reboundMm},
            {QStringLiteral("fs"), w.frontSteerDeg}, {QStringLiteral("rs"), w.rearSteerDeg},
            {QStringLiteral("wb"), w.wheelbaseMm}, {QStringLiteral("tf"), w.trackFrontMm},
            {QStringLiteral("tr"), w.trackRearMm}, {QStringLiteral("hz"), w.hubZMm},
            {QStringLiteral("co"), vec3ToArr(w.chassisOrigin)}};
    }
    captureSubDWave2State(f, o);
    return o;
}

void deserializeSubDState(Model::SubDSurfaceFeature& f, const QJsonObject& o)
{
    SubDCore::SubDCage cage;
    for (const auto& v : o.value(QStringLiteral("verts")).toArray()) cage.addVertex(arrToVec3(v.toArray()));
    const auto groups = o.value(QStringLiteral("groups")).toArray();
    const auto faces = o.value(QStringLiteral("faces")).toArray();
    for (int i = 0; i < faces.size(); ++i) {
        std::vector<int> fvs;
        for (const auto& idx : faces[i].toArray()) fvs.push_back(idx.toInt());
        cage.addFace(fvs, (i < groups.size()) ? groups[i].toInt(0) : 0);
    }
    for (const auto& c : o.value(QStringLiteral("creases")).toArray()) {
        const auto ca = c.toArray();
        if (ca.size() >= 3) cage.setEdgeCrease(ca[0].toInt(), ca[1].toInt(), ca[2].toDouble());
    }
    for (const auto& t : o.value(QStringLiteral("eTags")).toArray()) {
        const auto ta = t.toArray();
        if (ta.size() >= 3) cage.setEdgeBoundaryTag(ta[0].toInt(), ta[1].toInt(), ta[2].toInt());
    }
    for (const auto& p : o.value(QStringLiteral("pinned")).toArray()) cage.setVertexPinned(p.toInt(), true);
    for (const auto& p : o.value(QStringLiteral("freePull")).toArray()) cage.setVertexFreePull(p.toInt(), true);
    f.setCage(cage);

    std::vector<Model::SurfaceKeepOutRef> kos;
    for (const auto& kv : o.value(QStringLiteral("keepOuts")).toArray()) {
        const auto ko = kv.toObject();
        kos.push_back({ko.value(QStringLiteral("src")).toInt(-1), ko.value(QStringLiteral("lbl")).toString(),
                       ko.value(QStringLiteral("clr")).toDouble(15.0), ko.value(QStringLiteral("en")).toBool(true)});
    }
    f.setKeepOutRefs(kos);

    if (o.contains(QStringLiteral("sym"))) {
        const auto so = o.value(QStringLiteral("sym")).toObject();
        SubDCore::SymmetryPlaneSpec sp;
        sp.origin = arrToVec3(so.value(QStringLiteral("o")).toArray());
        sp.normal = arrToVec3(so.value(QStringLiteral("n")).toArray(), Eigen::Vector3d::UnitX());
        sp.mode = static_cast<SubDCore::SymmetryMode>(so.value(QStringLiteral("m")).toInt(0));
        sp.weldToleranceMm = so.value(QStringLiteral("tol")).toDouble(0.5);
        sp.lockG1Tangent = so.value(QStringLiteral("g1")).toBool(true);
        sp.softClampCenterline = so.value(QStringLiteral("sc")).toBool(true);
        f.setSymmetryPlane(sp);
    } else {
        f.setSymmetryPlane(std::nullopt);
    }

    if (o.contains(QStringLiteral("wa"))) {
        const auto wa = o.value(QStringLiteral("wa")).toObject();
        SubDCore::WheelArchParams wp;
        wp.tireOdMm = wa.value(QStringLiteral("od")).toDouble(680.0);
        wp.tireWidthMm = wa.value(QStringLiteral("tw")).toDouble(245.0);
        wp.bumpMm = wa.value(QStringLiteral("b")).toDouble(90.0);
        wp.reboundMm = wa.value(QStringLiteral("r")).toDouble(70.0);
        wp.frontSteerDeg = wa.value(QStringLiteral("fs")).toDouble(35.0);
        wp.rearSteerDeg = wa.value(QStringLiteral("rs")).toDouble(0.0);
        wp.wheelbaseMm = wa.value(QStringLiteral("wb")).toDouble(2600.0);
        wp.trackFrontMm = wa.value(QStringLiteral("tf")).toDouble(1580.0);
        wp.trackRearMm = wa.value(QStringLiteral("tr")).toDouble(1600.0);
        wp.hubZMm = wa.value(QStringLiteral("hz")).toDouble(340.0);
        wp.chassisOrigin = arrToVec3(wa.value(QStringLiteral("co")).toArray());
        f.setWheelArchParams(wp);
    } else {
        f.setWheelArchParams(std::nullopt);
    }

    SubDCore::ThickenOptions to;
    to.thicknessMm = o.value(QStringLiteral("thickMm")).toDouble(2.5);
    to.inward = o.value(QStringLiteral("inward")).toBool(true);
    to.rimProfile = static_cast<SubDCore::RimProfile>(o.value(QStringLiteral("rim")).toInt(0));
    to.moldClearanceOffsetMm = o.value(QStringLiteral("moldOff")).toDouble(0.0);
    to.clampWarnRatio = o.value(QStringLiteral("clampRat")).toDouble(0.70);
    to.maxEvenFactor = o.value(QStringLiteral("evenFac")).toDouble(to.maxEvenFactor);
    to.enableTukeyFilter = o.value(QStringLiteral("tukey")).toBool(to.enableTukeyFilter);
    to.enableSelfIntersectionGuard = o.value(QStringLiteral("siGuard")).toBool(to.enableSelfIntersectionGuard);
    to.flatRim = o.value(QStringLiteral("flatRim")).toBool(to.flatRim);
    to.rimCreaseSharpness = o.value(QStringLiteral("rimCr")).toDouble(to.rimCreaseSharpness);
    f.setThickenOptions(to);
    f.setThickenEnabled(o.value(QStringLiteral("thickenOn")).toBool(false));
    f.setKeepOpenShell(o.value(QStringLiteral("openShell")).toBool(false));

    SurfaceBRep::BRepConversionOptions co = f.convertOptions();
    co.packingMode = static_cast<SurfaceBRep::FacePackingMode>(o.value(QStringLiteral("pack")).toInt(0));
    co.maxIsolationLevel = o.value(QStringLiteral("isoLvl")).toInt(2);
    co.useInfSharpPatch = o.value(QStringLiteral("infSh")).toBool(co.useInfSharpPatch);
    co.boundaryMode = static_cast<SubDCore::BoundaryInterpolation>(o.value(QStringLiteral("bdyM")).toInt(static_cast<int>(co.boundaryMode)));
    co.sewingToleranceMm = o.value(QStringLiteral("sewTol")).toDouble(co.sewingToleranceMm);
    co.enableBfrG1Refinement = o.value(QStringLiteral("bfrG1")).toBool(co.enableBfrG1Refinement);
    co.makeSolidIfClosed = o.value(QStringLiteral("mkSol")).toBool(co.makeSolidIfClosed);
    co.targetEvG1Deg = o.value(QStringLiteral("evG1")).toDouble(co.targetEvG1Deg);
    f.setConvertOptions(co);

    Model::SurfaceDraftCheckConfig dc;
    dc.enabled = o.value(QStringLiteral("draftOn")).toBool(false);
    dc.pullDir = arrToVec3(o.value(QStringLiteral("draftDir")).toArray(), Eigen::Vector3d::UnitZ());
    dc.minDraftDeg = o.value(QStringLiteral("draftDeg")).toDouble(2.0);
    f.setDraftCheckConfig(dc);
    restoreSubDWave2State(f, o);
}

SubDCore::CleanTriMesh tessellateBrepForKeepOut(const TopoDS_Shape& shape, double deflectionMm = 0.8)
{
    SubDCore::CleanTriMesh out;
    if (shape.IsNull()) return out;
    try {
        BRepMesh_IncrementalMesh mesher(shape, deflectionMm, Standard_False, 0.35, Standard_True);
        (void)mesher;
        for (TopExp_Explorer fExp(shape, TopAbs_FACE); fExp.More(); fExp.Next()) {
            const TopoDS_Face f = TopoDS::Face(fExp.Current());
            TopLoc_Location loc;
            const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(f, loc);
            if (tri.IsNull() || tri->NbNodes() <= 0 || tri->NbTriangles() <= 0) continue;
            const gp_Trsf trsf = loc.Transformation();
            const int baseIdx = static_cast<int>(out.vertices.size());
            for (int ni = 1; ni <= tri->NbNodes(); ++ni) {
                const gp_Pnt p = tri->Node(ni).Transformed(trsf);
                out.vertices.emplace_back(p.X(), p.Y(), p.Z());
            }
            const bool rev = (f.Orientation() == TopAbs_REVERSED);
            for (int ti = 1; ti <= tri->NbTriangles(); ++ti) {
                int n1 = 0, n2 = 0, n3 = 0;
                tri->Triangle(ti).Get(n1, n2, n3);
                if (rev) std::swap(n2, n3);
                out.triangles.push_back({baseIdx + n1 - 1, baseIdx + n2 - 1, baseIdx + n3 - 1});
            }
        }
    } catch (const Standard_Failure&) {
        out.vertices.clear();
        out.triangles.clear();
    }
    return out;
}

std::shared_ptr<const Scan::ImmutableRawMesh> cleanTriToRawMesh(const SubDCore::CleanTriMesh& cm)
{
    std::vector<float> flat;
    std::vector<float> norms;
    flat.reserve(cm.triangles.size() * 9ULL);
    norms.reserve(cm.triangles.size() * 3ULL);
    for (const auto& t : cm.triangles) {
        if (t[0] < 0 || t[1] < 0 || t[2] < 0) continue;
        const auto& a = cm.vertices[static_cast<size_t>(t[0])];
        const auto& b = cm.vertices[static_cast<size_t>(t[1])];
        const auto& c = cm.vertices[static_cast<size_t>(t[2])];
        Eigen::Vector3d n = (b - a).cross(c - a);
        const double nl = n.norm();
        if (nl > 1e-12) n /= nl; else n = Eigen::Vector3d::UnitZ();
        flat.insert(flat.end(), {
            static_cast<float>(a.x()), static_cast<float>(a.y()), static_cast<float>(a.z()),
            static_cast<float>(b.x()), static_cast<float>(b.y()), static_cast<float>(b.z()),
            static_cast<float>(c.x()), static_cast<float>(c.y()), static_cast<float>(c.z())});
        norms.insert(norms.end(), {static_cast<float>(n.x()), static_cast<float>(n.y()), static_cast<float>(n.z())});
    }
    return Scan::ImmutableRawMesh::fromTriangleSoup(std::move(flat), std::move(norms));
}

} // namespace

bool hasSurfaceDomainFeatures(const CadWorkspaceDocument& ws)
{
    for (const auto* f : ws.partDocument().features()) {
        if (dynamic_cast<const Model::SubDSurfaceFeature*>(f) != nullptr ||
            dynamic_cast<const Model::SubD3DCurveFeature*>(f) != nullptr) return true;
    }
    return false;
}

QJsonObject captureSurfaceDomainState(const CadWorkspaceDocument& ws)
{
    QJsonArray arr;
    for (const auto* f : ws.partDocument().features()) {
        if (const auto* subd = dynamic_cast<const Model::SubDSurfaceFeature*>(f)) arr.append(serializeSubDState(*subd));
    }
    return arr.isEmpty() ? QJsonObject{} : QJsonObject{{QStringLiteral("subdFeatures"), arr}};
}

bool restoreSurfaceDomainState(CadWorkspaceDocument& ws, const QJsonObject& snap, QString* /*errorOut*/)
{
    if (!snap.contains(QStringLiteral("surface")) || !snap.value(QStringLiteral("surface")).isObject()) return true;
    const QJsonArray arr = snap.value(QStringLiteral("surface")).toObject().value(QStringLiteral("subdFeatures")).toArray();
    for (const auto& v : arr) {
        const auto o = v.toObject();
        if (auto* subd = dynamic_cast<Model::SubDSurfaceFeature*>(ws.partDocument().feature(o.value(QStringLiteral("id")).toInt(-1)))) {
            deserializeSubDState(*subd, o);
            ws.partDocument().markDirty(subd->id());
        }
    }
    return true;
}

void appendSurfaceDomainDigest(QCryptographicHash& sha, const CadWorkspaceDocument& ws)
{
    bool any = false;
    for (const auto* f : ws.partDocument().features()) {
        const auto* subd = dynamic_cast<const Model::SubDSurfaceFeature*>(f);
        if (!subd) continue;
        if (!any) { sha.addData("|surf:"); any = true; }
        sha.addData(QByteArray::number(subd->id()));
        sha.addData(":"); sha.addData(subd->computeCageSha256().left(24).toLatin1());
        sha.addData(":T"); sha.addData(subd->thickenEnabled() ? "1" : "0");
        sha.addData(":O"); sha.addData(subd->keepOpenShell() ? "1" : "0");
        sha.addData(":K"); sha.addData(QByteArray::number(static_cast<int>(subd->keepOutRefs().size())));
        for (const auto& kr : subd->keepOutRefs()) {
            sha.addData("("); sha.addData(QByteArray::number(kr.sourceObjectId));
            sha.addData(","); sha.addData(QByteArray::number(kr.minClearanceMm, 'f', 3));
            sha.addData(kr.enabled ? ",1)" : ",0)");
        }
        sha.addData(":W");
        if (subd->wheelArchParams().has_value()) {
            const auto& w = *subd->wheelArchParams();
            sha.addData(QByteArray::number(w.tireOdMm, 'f', 2)); sha.addData(",");
            sha.addData(QByteArray::number(w.tireWidthMm, 'f', 2)); sha.addData(",");
            sha.addData(QByteArray::number(w.bumpMm, 'f', 2)); sha.addData(",");
            sha.addData(QByteArray::number(w.frontSteerDeg, 'f', 2));
        } else {
            sha.addData("0");
        }
        sha.addData(":D"); sha.addData(subd->draftCheckConfig().enabled ? "1," : "0,");
        sha.addData(QByteArray::number(subd->draftCheckConfig().minDraftDeg, 'f', 2));
        sha.addData("|");
    }
    appendSubD3DCurveDomainDigest(sha, ws);
}

SubDCore::SubDCage effectiveSubDCageForQuery(const Model::SubDSurfaceFeature& subd)
{
    if (subd.wave2Ext().hasAnyWave2Data()) return subd.evaluatedSurfaceCage();
    if (subd.symmetryPlane().has_value() && !subd.cage().empty()) {
        const auto symRes = SubDCore::SubDSymmetryOps::applyLiveSymmetry(subd.cage(), *subd.symmetryPlane());
        if (symRes.ok && !symRes.symmetricCage.empty()) return symRes.symmetricCage;
    }
    return subd.cage();
}

int parseSurfaceFeatureId(const Model::ParamBag& bag, const QString& key)
{
    const auto* pv = bag.find(key);
    if (!pv) return -1;
    if (pv->kind == Model::ParamKind::ObjectIdRef || pv->kind == Model::ParamKind::Integer) return pv->intVal;
    QString s = pv->stringVal.trimmed();
    if (s.startsWith(QLatin1String("Feature_"), Qt::CaseInsensitive)) s = s.mid(8);
    else if (s.startsWith(QLatin1String("SURF"), Qt::CaseInsensitive)) s = s.mid(4);
    else if (s.startsWith(QLatin1Char('B'), Qt::CaseInsensitive)) s = s.mid(1);
    bool ok = false;
    const int parsed = s.toInt(&ok);
    return ok ? parsed : -1;
}

Model::SubDSurfaceFeature* resolveSubDFeature(Model::PartDocument& doc, const Model::ParamBag& bag, const QString& key)
{
    const int fid = parseSurfaceFeatureId(bag, key);
    if (fid > 0) {
        if (auto* sf = dynamic_cast<Model::SubDSurfaceFeature*>(doc.feature(fid))) return sf;
        if (const auto* b = doc.bodyRegistry().findBody(fid)) {
            if (auto* sf = dynamic_cast<Model::SubDSurfaceFeature*>(doc.feature(b->sourceFeatureId))) return sf;
        }
    }
    const auto feats = doc.features();
    for (auto it = feats.rbegin(); it != feats.rend(); ++it) {
        if (auto* sf = dynamic_cast<Model::SubDSurfaceFeature*>(*it)) return sf;
    }
    return nullptr;
}

Model::IFeature* resolveSurfaceTargetFeature(Model::PartDocument& doc, const Model::ParamBag& bag, const QString& key)
{
    const int fid = parseSurfaceFeatureId(bag, key);
    if (fid > 0) {
        if (auto* f = doc.feature(fid)) return f;
        if (const auto* b = doc.bodyRegistry().findBody(fid)) {
            if (auto* f = doc.feature(b->lastFeatureId)) return f;
            if (auto* f = doc.feature(b->sourceFeatureId)) return f;
        }
    }
    return resolveSubDFeature(doc, bag, key);
}

SubDCore::CleanTriMesh buildSyntheticSurfaceMesh(const QString& preset,
                                                 double sizeXMm,
                                                 double sizeYMm,
                                                 double bulgeMm,
                                                 int gridU,
                                                 int gridV,
                                                 const Eigen::Vector3d& center)
{
    SubDCore::CleanTriMesh out;
    const int nu = std::clamp(gridU, 4, 64);
    const int nv = std::clamp(gridV, 4, 64);
    const bool cylArc = (preset.compare(QLatin1String("CylindricalFairing"), Qt::CaseInsensitive) == 0);
    const double radiusMm = std::max(30.0, sizeXMm);

    out.vertices.reserve(static_cast<size_t>((nu + 1) * (nv + 1)));
    for (int j = 0; j <= nv; ++j) {
        const double v = static_cast<double>(j) / static_cast<double>(nv);
        const double y = (v - 0.5) * sizeYMm;
        for (int i = 0; i <= nu; ++i) {
            const double u = static_cast<double>(i) / static_cast<double>(nu);
            if (cylArc) {
                const double theta = ((u - 0.5) * sizeXMm) / radiusMm;
                out.vertices.push_back(center + Eigen::Vector3d(radiusMm * std::sin(theta), y, radiusMm * std::cos(theta) + bulgeMm * std::sin(kPi * v)));
            } else {
                out.vertices.push_back(center + Eigen::Vector3d((u - 0.5) * sizeXMm, y, bulgeMm * std::sin(kPi * u) * std::sin(kPi * v)));
            }
        }
    }
    out.triangles.reserve(static_cast<size_t>(nu * nv * 2));
    for (int j = 0; j < nv; ++j) {
        for (int i = 0; i < nu; ++i) {
            const int v00 = j * (nu + 1) + i;
            out.triangles.push_back({v00, v00 + 1, v00 + nu + 2});
            out.triangles.push_back({v00, v00 + nu + 2, v00 + nu + 1});
        }
    }
    return out;
}

std::shared_ptr<const Scan::ScanBvh> buildOrFetchSurfaceTargetBvh(
    const CadWorkspaceDocument& ws,
    const Model::ParamBag& bag,
    SubDCore::CleanTriMesh* outCleanMesh)
{
    const QString preset = bag.stringOr(QStringLiteral("syntheticPreset"), QString()).trimmed();
    if (preset.isEmpty() && ws.rawScanMesh() && !ws.rawScanMesh()->empty()) {
        const auto& raw = *ws.rawScanMesh();
        const auto& tr = ws.scanState().transform;
        const auto& cb = ws.scanState().cropBox;
        const bool cropped = cb.valid;
        const float* vd = raw.vertexData();
        const size_t nTri = static_cast<size_t>(raw.triangleCount());
        std::vector<float> soup;
        soup.reserve(nTri * 9ULL);
        for (size_t ti = 0; ti < nTri; ++ti) {
            const float* tp = vd + ti * 9ULL;
            const Eigen::Vector3d p0 = tr.rawToWorld(Eigen::Vector3d(tp[0], tp[1], tp[2]));
            const Eigen::Vector3d p1 = tr.rawToWorld(Eigen::Vector3d(tp[3], tp[4], tp[5]));
            const Eigen::Vector3d p2 = tr.rawToWorld(Eigen::Vector3d(tp[6], tp[7], tp[8]));
            if (cropped) {
                const Eigen::Vector3d cen = (p0 + p1 + p2) / 3.0;
                if (cen.x() < cb.min[0] || cen.x() > cb.max[0] ||
                    cen.y() < cb.min[1] || cen.y() > cb.max[1] ||
                    cen.z() < cb.min[2] || cen.z() > cb.max[2]) continue;
            }
            soup.insert(soup.end(), {static_cast<float>(p0.x()), static_cast<float>(p0.y()), static_cast<float>(p0.z()),
                                     static_cast<float>(p1.x()), static_cast<float>(p1.y()), static_cast<float>(p1.z()),
                                     static_cast<float>(p2.x()), static_cast<float>(p2.y()), static_cast<float>(p2.z())});
        }
        SubDCore::RoiCleanOptions cOpts;
        cOpts.weldTolMm = 1e-3;
        cOpts.isolateLargestComponent = false; cOpts.splitPinchVertices = false;
        cOpts.dropNonManifoldTriangles = true; cOpts.fillPinholes = false; cOpts.smoothBoundaryIterations = 0;
        const auto cleaned = SubDCore::ScanRoiMeshCleaner::cleanTriangleSoup(soup, cOpts);
        if (cleaned.ok && !cleaned.mesh.empty()) {
            if (outCleanMesh) *outCleanMesh = cleaned.mesh;
            Scan::ScanBvhBuildOptions bOpts;
            bOpts.forceSingleThread = true;
            return Scan::ScanBvh::build(cleanTriToRawMesh(cleaned.mesh), bOpts);
        }
    }

    SubDCore::CleanTriMesh synth = buildSyntheticSurfaceMesh(
        preset.isEmpty() ? QStringLiteral("CurvedDome") : preset,
        bag.lengthOr(QStringLiteral("sizeXMm"), 240.0),
        bag.lengthOr(QStringLiteral("sizeYMm"), 180.0),
        bag.lengthOr(QStringLiteral("bulgeMm"), 22.0),
        bag.intOr(QStringLiteral("gridU"), 24),
        bag.intOr(QStringLiteral("gridV"), 20),
        bag.vec3Or(QStringLiteral("center"), Eigen::Vector3d::Zero()));
    if (outCleanMesh) *outCleanMesh = synth;
    Scan::ScanBvhBuildOptions bOpts;
    bOpts.forceSingleThread = true;
    return Scan::ScanBvh::build(cleanTriToRawMesh(synth), bOpts);
}

std::vector<SubDCore::KeepOutSourceMesh> collectSurfaceKeepOutSources(
    const CadWorkspaceDocument& ws,
    const Model::SubDSurfaceFeature& subd,
    double& outDefaultMinClearanceMm,
    std::vector<SubDCore::WheelArchEnvelope>& outWheelEnvelopes)
{
    outDefaultMinClearanceMm = 15.0;
    outWheelEnvelopes.clear();
    std::vector<SubDCore::KeepOutSourceMesh> sources;

    if (subd.wheelArchParams().has_value()) {
        const auto wa = SubDCore::WheelArchEnvelopeBuilder::buildFourWheelEnvelopes(*subd.wheelArchParams());
        if (wa.ok) outWheelEnvelopes = wa.envelopes;
    }

    const auto& part = ws.partDocument();
    bool hasExplicitClr = false;
    for (const auto& kref : subd.keepOutRefs()) {
        if (!kref.enabled) continue;
        outDefaultMinClearanceMm = hasExplicitClr ? std::max(outDefaultMinClearanceMm, kref.minClearanceMm) : kref.minClearanceMm;
        hasExplicitClr = true;
        if (kref.sourceObjectId < 0) {
            if (ws.rawScanMesh() && !ws.rawScanMesh()->empty()) {
                sources.push_back({kref.label.isEmpty() ? std::string("ScanMesh") : kref.label.toStdString(), ws.rawScanMesh(), {}, false});
            }
            continue;
        }
        const auto* feat = part.feature(kref.sourceObjectId);
        const bool validFeat = feat && feat->id() != subd.id() && !feat->isSuppressed() && feat->hasShape();
        const auto* member = ws.tubeAssembly().member(kref.sourceObjectId);
        const bool validTube = member && !member->activeShape().IsNull();
        const bool preferTube = validTube && (!validFeat ||
            (!kref.label.isEmpty() && member->name() == kref.label && feat->name() != kref.label));
        if (preferTube) {
            TopoDS_Shape keepOutShape;
            QString err;
            const double outerR = member->isBoxSection()
                ? 0.5 * std::min(member->cutWeldSpec.sectionWidthMm, member->cutWeldSpec.sectionHeightMm)
                : member->outerRadiusMm();
            if (!TubeCore::TubeSolidBuilder::buildExtendedSolidCutter(*member, outerR, 0.0, keepOutShape, err) ||
                keepOutShape.IsNull()) {
                keepOutShape = member->activeShape();
            }
            auto tri = tessellateBrepForKeepOut(keepOutShape);
            if (!tri.empty()) {
                sources.push_back({kref.label.isEmpty() ? member->name().toStdString() : kref.label.toStdString(), {}, std::move(tri), true});
            }
        } else if (validFeat) {
            auto tri = tessellateBrepForKeepOut(feat->shape());
            if (!tri.empty()) {
                sources.push_back({kref.label.isEmpty() ? feat->name().toStdString() : kref.label.toStdString(), {}, std::move(tri), true});
            }
        }
    }
    return sources;
}

} // namespace TubeCAD::Workspace::detail
