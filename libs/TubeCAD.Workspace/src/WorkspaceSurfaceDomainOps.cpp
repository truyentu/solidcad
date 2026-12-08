// libs/TubeCAD.Workspace/src/WorkspaceSurfaceDomainOps.cpp
// Layer 2 reversible Surface/Sub-D domain ops 1..8 (Primitive, Loft, OffsetWrap, SmartROI, AutoQuadWrap, Crease, Symmetry, FlattenPad).
#include "WorkspaceSurfaceDomainOps.h"
#include "WorkspaceSurfaceWave2Ops.h"

#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SubDCore/InstantMeshesAdapter.h>
#include <TubeCAD/SubDCore/ScanSmartRoiOps.h>
#include <TubeCAD/SubDCore/SubDPrimitivesExt.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>
#include <cmath>
#include <utility>

namespace TubeCAD::Workspace::detail {

namespace {

constexpr double kPi = 3.14159265358979323846;

Eigen::Vector3d arrToVec3(const QJsonArray& a, const Eigen::Vector3d& fb = Eigen::Vector3d::Zero())
{
    if (a.size() < 3) return fb;
    return {a[0].toDouble(fb.x()), a[1].toDouble(fb.y()), a[2].toDouble(fb.z())};
}

SubDCore::RimProfile parseRimProfile(const QString& s)
{
    if (s.compare(QLatin1String("Rounded"), Qt::CaseInsensitive) == 0) return SubDCore::RimProfile::Rounded;
    if (s.compare(QLatin1String("Flat"), Qt::CaseInsensitive) == 0) return SubDCore::RimProfile::Flat;
    return SubDCore::RimProfile::SoftBevel;
}

void applyConvertPreset(const QString& preset, SurfaceBRep::BRepConversionOptions& co)
{
    if (preset.compare(QLatin1String("Fast"), Qt::CaseInsensitive) == 0) {
        co.maxIsolationLevel = 1;
        co.packingMode = SurfaceBRep::FacePackingMode::Normal;
    } else if (preset.compare(QLatin1String("High"), Qt::CaseInsensitive) == 0) {
        co.maxIsolationLevel = 3;
        co.packingMode = SurfaceBRep::FacePackingMode::Normal;
    } else if (preset.compare(QLatin1String("OneToOne"), Qt::CaseInsensitive) == 0) {
        co.maxIsolationLevel = 2;
        co.packingMode = SurfaceBRep::FacePackingMode::OneToOne;
    } else {
        co.maxIsolationLevel = 2;
        co.packingMode = SurfaceBRep::FacePackingMode::Normal;
    }
}

} // namespace

bool executeSurfaceDomainOp(CadWorkspaceDocument& ws,
                            const QString& domainTypeId,
                            const QString& name,
                            Model::ParamBag& bag,
                            std::vector<int>& outCreatedPartFeatureIds,
                            QString* errorOut)
{
    auto& doc = ws.partDocument();

    // 1. surface.subd_primitive
    if (domainTypeId == QLatin1String("surface.subd_primitive")) {
        const QString kind = bag.stringOr(QStringLiteral("primitiveKind"), QStringLiteral("CurvedPatch"));
        const double sx = bag.lengthOr(QStringLiteral("sizeXMm"), 200.0);
        const double sy = bag.lengthOr(QStringLiteral("sizeYMm"), 150.0);
        const double sz = bag.lengthOr(QStringLiteral("sizeZMm"), 80.0);
        const int nx = std::clamp(bag.intOr(QStringLiteral("nx"), 6), 1, 64);
        const int ny = std::clamp(bag.intOr(QStringLiteral("ny"), 6), 1, 64);
        const int nz = std::clamp(bag.intOr(QStringLiteral("nz"), 2), 1, 32);
        const double bulge = bag.lengthOr(QStringLiteral("bulgeMm"), 18.0);
        const Eigen::Vector3d center = bag.vec3Or(QStringLiteral("center"), Eigen::Vector3d::Zero());

        SubDCore::SubDCage cage;
        if (kind.compare(QLatin1String("Box"), Qt::CaseInsensitive) == 0) {
            cage = SubDCore::SubDCage::makeBox(sx, sy, sz, nx, ny, nz);
        } else if (kind.compare(QLatin1String("Plane"), Qt::CaseInsensitive) == 0) {
            cage = SubDCore::SubDCage::makePlaneGrid(sx, sy, nx, ny);
        } else if (kind.compare(QLatin1String("Cylinder"), Qt::CaseInsensitive) == 0) {
            const double rad = bag.lengthOr(QStringLiteral("radiusMm"), 60.0);
            const double h = bag.lengthOr(QStringLiteral("heightMm"), 160.0);
            const int rSeg = std::clamp(bag.intOr(QStringLiteral("radialSegs"), 12), 4, 64);
            const int hSeg = std::clamp(bag.intOr(QStringLiteral("heightSegs"), 4), 1, 32);
            cage = SubDCore::SubDCage::makeCylinder(rad, h, rSeg, hSeg, bag.boolOr(QStringLiteral("capped"), false));
        } else if (kind.compare(QLatin1String("CurvedBoxWithEVs"), Qt::CaseInsensitive) == 0) {
            cage = SubDCore::SubDCage::makeCurvedBoxWithEVs(sx, sy, sz, bulge, true);
        } else if (kind.compare(QLatin1String("CylindricalFairing"), Qt::CaseInsensitive) == 0) {
            const double rad = bag.lengthOr(QStringLiteral("radiusMm"), 120.0);
            for (int j = 0; j <= ny; ++j) {
                const double y = -0.5 * sy + sy * (static_cast<double>(j) / static_cast<double>(ny));
                for (int i = 0; i <= nx; ++i) {
                    const double u = -0.5 * sx + sx * (static_cast<double>(i) / static_cast<double>(nx));
                    const double th = u / std::max(20.0, rad);
                    cage.addVertex({rad * std::sin(th), y, rad * std::cos(th)});
                }
            }
            for (int j = 0; j < ny; ++j) {
                for (int i = 0; i < nx; ++i) {
                    const int v00 = j * (nx + 1) + i;
                    cage.addFace({v00, v00 + 1, v00 + nx + 2, v00 + nx + 1});
                }
            }
        } else {
            cage = SubDCore::SubDCage::makeCurvedOpenPatch(sx, sy, nx, ny, bulge);
        }
        if (center.norm() > 1e-9) {
            for (auto& v : cage.vertices()) v += center;
        }
        if (bag.boolOr(QStringLiteral("injectSelfIntersectFold"), false) && cage.vertexCount() >= 4 && nx >= 2) {
            const size_t mid = cage.vertexCount() / 2ULL;
            if (mid + 1 < cage.vertexCount()) std::swap(cage.vertices()[mid], cage.vertices()[mid + 1]);
        }

        auto feat = std::make_unique<Model::SubDSurfaceFeature>(doc.nextObjectId());
        feat->setName(name.isEmpty() ? QStringLiteral("SubDFairing") : name);
        feat->setCage(cage);
        if (bag.boolOr(QStringLiteral("thickenEnabled"), false)) {
            SubDCore::ThickenOptions to;
            to.thicknessMm = bag.lengthOr(QStringLiteral("thicknessMm"), 2.5);
            to.inward = bag.boolOr(QStringLiteral("inward"), true);
            to.rimProfile = parseRimProfile(bag.stringOr(QStringLiteral("rimProfile"), QStringLiteral("SoftBevel")));
            to.moldClearanceOffsetMm = bag.lengthOr(QStringLiteral("moldClearanceOffsetMm"), 0.0);
            feat->setThickenOptions(to);
            feat->setThickenEnabled(true);
        }
        feat->setKeepOpenShell(bag.boolOr(QStringLiteral("keepOpenShell"), false));
        auto co = feat->convertOptions();
        applyConvertPreset(bag.stringOr(QStringLiteral("preset"), QStringLiteral("Normal")), co);
        feat->setConvertOptions(co);
        if (bag.boolOr(QStringLiteral("draftCheckEnabled"), false)) {
            Model::SurfaceDraftCheckConfig dc;
            dc.enabled = true;
            dc.pullDir = bag.vec3Or(QStringLiteral("draftPullDir"), Eigen::Vector3d::UnitZ());
            dc.minDraftDeg = bag.angleOr(QStringLiteral("minDraftDeg"), 2.0);
            feat->setDraftCheckConfig(dc);
        }

        const int fid = feat->id();
        doc.addFeature(std::move(feat));
        doc.markDirty(fid);
        outCreatedPartFeatureIds.push_back(fid);
        bag.setInt(QStringLiteral("assignedFeatureId"), fid);
        return true;
    }

    // 2. surface.subd_loft
    if (domainTypeId == QLatin1String("surface.subd_loft")) {
        std::vector<SubDCore::LoftProfileLoop> profiles;
        const QString jsonStr = bag.stringOr(QStringLiteral("profilesJson"));
        if (!jsonStr.isEmpty()) {
            const QJsonArray arr = QJsonDocument::fromJson(jsonStr.toUtf8()).array();
            for (int pi = 0; pi < arr.size(); ++pi) {
                SubDCore::LoftProfileLoop loop;
                loop.name = "Profile_" + std::to_string(pi);
                loop.closed = true;
                for (const auto& pv : arr[pi].toArray()) loop.points.push_back(arrToVec3(pv.toArray()));
                if (loop.points.size() >= 3) profiles.push_back(std::move(loop));
            }
        } else {
            const double len = bag.lengthOr(QStringLiteral("lengthMm"), 220.0);
            const double r0 = bag.lengthOr(QStringLiteral("startRadiusMm"), 45.0);
            const double r1 = bag.lengthOr(QStringLiteral("endRadiusMm"), 65.0);
            const int nPts = std::clamp(bag.intOr(QStringLiteral("uSpans"), 12), 6, 32);
            for (int s = 0; s < 3; ++s) {
                const double t = 0.5 * static_cast<double>(s);
                const double rad = r0 + (r1 - r0) * t + 8.0 * std::sin(kPi * t);
                SubDCore::LoftProfileLoop lp;
                lp.name = "Sec_" + std::to_string(s);
                for (int k = 0; k < nPts; ++k) {
                    const double a = 2.0 * kPi * static_cast<double>(k) / static_cast<double>(nPts);
                    lp.points.emplace_back(t * len, rad * std::cos(a), rad * std::sin(a));
                }
                profiles.push_back(std::move(lp));
            }
        }
        SubDCore::SubDLoftOptions lOpts;
        lOpts.uSpans = std::clamp(bag.intOr(QStringLiteral("uSpans"), 12), 4, 48);
        lOpts.vSpansPerSeg = std::clamp(bag.intOr(QStringLiteral("vSpansPerSeg"), 2), 1, 16);
        lOpts.closedLoop = bag.boolOr(QStringLiteral("closedLoop"), false);
        lOpts.alignSeams = bag.boolOr(QStringLiteral("alignSeams"), true);
        const auto lRes = SubDCore::SubDPrimitivesExt::makeSubDLoft(profiles, lOpts);
        if (!lRes.ok) {
            if (errorOut) *errorOut = QString::fromStdString(lRes.diagnosticCode + ": " + lRes.errorMessage);
            return false;
        }
        auto feat = std::make_unique<Model::SubDSurfaceFeature>(doc.nextObjectId());
        feat->setName(name.isEmpty() ? QStringLiteral("SubDLoft") : name);
        feat->setCage(lRes.cage);
        feat->setKeepOpenShell(bag.boolOr(QStringLiteral("keepOpenShell"), true));
        const int fid = feat->id();
        doc.addFeature(std::move(feat));
        doc.markDirty(fid);
        outCreatedPartFeatureIds.push_back(fid);
        bag.setInt(QStringLiteral("assignedFeatureId"), fid);
        return true;
    }

    // 3. surface.subd_offset_wrap
    if (domainTypeId == QLatin1String("surface.subd_offset_wrap")) {
        SubDCore::OffsetWrapOptions opts;
        opts.offsetMm = bag.lengthOr(QStringLiteral("offsetMm"), 12.0);
        opts.targetQuads = std::clamp(bag.intOr(QStringLiteral("targetQuads"), 120), 12, 800);
        const QString cov = bag.stringOr(QStringLiteral("coverage"), QStringLiteral("FullWrap"));
        if (cov.compare(QLatin1String("HalfSymmetry"), Qt::CaseInsensitive) == 0) opts.coverage = SubDCore::OffsetWrapCoverage::HalfSymmetry;
        else if (cov.compare(QLatin1String("TopHood"), Qt::CaseInsensitive) == 0) opts.coverage = SubDCore::OffsetWrapCoverage::TopHood;
        opts.useSymmetryPlane = bag.boolOr(QStringLiteral("useSymmetryPlane"), false);

        SubDCore::OffsetWrapResult wRes;
        if (bag.contains(QStringLiteral("boundsMin")) && bag.contains(QStringLiteral("boundsMax"))) {
            const Eigen::Vector3d bMin = bag.vec3Or(QStringLiteral("boundsMin"), Eigen::Vector3d(-100, -80, -40));
            const Eigen::Vector3d bMax = bag.vec3Or(QStringLiteral("boundsMax"), Eigen::Vector3d(100, 80, 40));
            Scan::BoundingBox3f bb;
            bb.min[0] = static_cast<float>(bMin.x()); bb.min[1] = static_cast<float>(bMin.y()); bb.min[2] = static_cast<float>(bMin.z());
            bb.max[0] = static_cast<float>(bMax.x()); bb.max[1] = static_cast<float>(bMax.y()); bb.max[2] = static_cast<float>(bMax.z());
            bb.valid = true;
            wRes = SubDCore::SubDPrimitivesExt::makeOffsetWrapFromBounds(bb, opts);
        } else {
            auto bvh = buildOrFetchSurfaceTargetBvh(ws, bag);
            wRes = bvh ? SubDCore::SubDPrimitivesExt::makeOffsetWrap(bvh, opts) : SubDCore::OffsetWrapResult{};
        }
        if (!wRes.ok) {
            if (errorOut) *errorOut = QString::fromStdString(wRes.errorMessage);
            return false;
        }
        auto feat = std::make_unique<Model::SubDSurfaceFeature>(doc.nextObjectId());
        feat->setName(name.isEmpty() ? QStringLiteral("SubDOffsetWrap") : name);
        feat->setCage(wRes.cage);
        feat->setKeepOpenShell(bag.boolOr(QStringLiteral("keepOpenShell"), false));
        const int fid = feat->id();
        doc.addFeature(std::move(feat));
        doc.markDirty(fid);
        outCreatedPartFeatureIds.push_back(fid);
        bag.setInt(QStringLiteral("assignedFeatureId"), fid);
        return true;
    }

    // 4. surface.scan_smart_roi
    if (domainTypeId == QLatin1String("surface.scan_smart_roi")) {
        SubDCore::SmartRoiOptions rOpts;
        const QString mode = bag.stringOr(QStringLiteral("mode"), QStringLiteral("Box"));
        if (mode.compare(QLatin1String("PlaneCut"), Qt::CaseInsensitive) == 0) {
            rOpts.mode = SubDCore::SmartRoiMode::PlaneCut;
            rOpts.planeCut.origin = bag.vec3Or(QStringLiteral("planeOrigin"), Eigen::Vector3d::Zero());
            rOpts.planeCut.normal = bag.vec3Or(QStringLiteral("planeNormal"), Eigen::Vector3d::UnitZ());
        } else if (mode.compare(QLatin1String("CurvedSurfaceFlood"), Qt::CaseInsensitive) == 0) {
            rOpts.mode = SubDCore::SmartRoiMode::CurvedSurfaceFlood;
            rOpts.curvedFlood.seedPoint = bag.vec3Or(QStringLiteral("seedPoint"), Eigen::Vector3d::Zero());
            rOpts.curvedFlood.maxDihedralDeg = bag.angleOr(QStringLiteral("maxDihedralDeg"), 18.0);
        } else {
            rOpts.mode = SubDCore::SmartRoiMode::Box;
            const Eigen::Vector3d bMin = bag.vec3Or(QStringLiteral("minMm"), Eigen::Vector3d(-500, -500, -500));
            const Eigen::Vector3d bMax = bag.vec3Or(QStringLiteral("maxMm"), Eigen::Vector3d(500, 500, 500));
            rOpts.box.min[0] = static_cast<float>(bMin.x()); rOpts.box.min[1] = static_cast<float>(bMin.y()); rOpts.box.min[2] = static_cast<float>(bMin.z());
            rOpts.box.max[0] = static_cast<float>(bMax.x()); rOpts.box.max[1] = static_cast<float>(bMax.y()); rOpts.box.max[2] = static_cast<float>(bMax.z());
            rOpts.box.valid = true;
            ws.scanState().cropBox = rOpts.box;
        }
        rOpts.preserveNonPinholeHoles = bag.boolOr(QStringLiteral("preserveHoles"), true);
        if (ws.rawScanMesh() && ws.scanBvh() && !ws.rawScanMesh()->empty()) {
            const auto roi = SubDCore::ScanSmartRoiOps::extractAndClean(*ws.rawScanMesh(), *ws.scanBvh(), rOpts);
            if (!roi.ok) {
                if (errorOut) *errorOut = QString::fromStdString(roi.diagnosticCode + ": " + roi.errorMessage);
                return false;
            }
            bag.setInt(QStringLiteral("selectedTriangleCount"), static_cast<int>(roi.selectedRawTriangleCount));
            bag.setInt(QStringLiteral("pinholesFilledCount"), static_cast<int>(roi.pinholesFilledCount));
            bag.setInt(QStringLiteral("preservedHoleLoopCount"), static_cast<int>(roi.preservedHoleLoopCount));
        }
        if (auto* sf = resolveSubDFeature(doc, bag)) sf->setRoiOptions(rOpts);
        return true;
    }

    // 5. surface.auto_quad_wrap
    if (domainTypeId == QLatin1String("surface.auto_quad_wrap")) {
        SubDCore::CleanTriMesh mesh;
        auto bvh = buildOrFetchSurfaceTargetBvh(ws, bag, &mesh);
        if (!bvh || mesh.empty()) {
            if (errorOut) *errorOut = QStringLiteral("surface.auto_quad_wrap failed to prepare source mesh.");
            return false;
        }
        SubDCore::QuadRemeshOptions qOpts;
        qOpts.targetFaces = std::clamp(bag.intOr(QStringLiteral("targetFaces"), 300), 16, 2000);
        qOpts.creaseAngleDeg = bag.angleOr(QStringLiteral("creaseAngleDeg"), 35.0);
        qOpts.alignToBoundaries = bag.boolOr(QStringLiteral("alignToBoundaries"), true);
        qOpts.pureQuad = bag.boolOr(QStringLiteral("pureQuad"), true);
        qOpts.deterministic = true;
        qOpts.useSymmetryGuide = bag.boolOr(QStringLiteral("useSymmetryGuide"), false);

        SubDCore::InstantMeshesAdapter adapter;
        const auto qRes = adapter.remesh(mesh, qOpts);
        if (!qRes.ok || qRes.cage.empty()) {
            if (errorOut) *errorOut = QString::fromStdString(qRes.errorMessage);
            return false;
        }
        auto feat = std::make_unique<Model::SubDSurfaceFeature>(doc.nextObjectId());
        feat->setName(name.isEmpty() ? QStringLiteral("AutoQuadWrap") : name);
        feat->setCage(qRes.cage);
        feat->setQuadRemeshOptions(qOpts);
        feat->setKeepOpenShell(bag.boolOr(QStringLiteral("keepOpenShell"), true));
        auto co = feat->convertOptions();
        applyConvertPreset(bag.stringOr(QStringLiteral("preset"), QStringLiteral("Normal")), co);
        feat->setConvertOptions(co);
        const int fid = feat->id();
        doc.addFeature(std::move(feat));
        doc.markDirty(fid);
        outCreatedPartFeatureIds.push_back(fid);
        bag.setInt(QStringLiteral("assignedFeatureId"), fid);
        bag.setInt(QStringLiteral("quadFaceCount"), static_cast<int>(qRes.stats.quadFaceCount));
        return true;
    }

    // 6. surface.crease_edges
    if (domainTypeId == QLatin1String("surface.crease_edges")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.crease_edges: SubDSurfaceFeature not found."); return false; }
        std::vector<SubDCore::EdgePair> edges;
        const QString edgesJson = bag.stringOr(QStringLiteral("edgesJson"));
        if (!edgesJson.isEmpty()) {
            for (const auto& ev : QJsonDocument::fromJson(edgesJson.toUtf8()).array()) {
                const auto ea = ev.toArray();
                if (ea.size() >= 2) edges.emplace_back(ea[0].toInt(), ea[1].toInt());
            }
        } else {
            const auto emap = sf->cage().buildEdgeMap();
            const QString selMode = bag.stringOr(QStringLiteral("selectionMode"), QStringLiteral("Boundary"));
            for (const auto& kv : emap) {
                if (selMode.compare(QLatin1String("All"), Qt::CaseInsensitive) == 0 || kv.second.incidentFaces.size() == 1ULL) {
                    edges.emplace_back(kv.second.v0, kv.second.v1);
                }
            }
        }
        const auto res = SubDCore::SubDTopologyOps::paintCrease(
            sf->mutableCage(), edges, bag.lengthOr(QStringLiteral("creasePercent"), 80.0),
            bag.boolOr(QStringLiteral("autoFadeDartTips"), true));
        if (!res.ok) { if (errorOut) *errorOut = QString::fromStdString(res.errorMessage); return false; }
        sf->setDirty(true);
        doc.markDirty(sf->id());
        return true;
    }

    // 7. surface.live_symmetry
    if (domainTypeId == QLatin1String("surface.live_symmetry")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.live_symmetry: SubDSurfaceFeature not found."); return false; }
        SubDCore::SymmetryPlaneSpec spec;
        spec.origin = bag.vec3Or(QStringLiteral("origin"), Eigen::Vector3d::Zero());
        const QString planeName = bag.stringOr(QStringLiteral("planeName"), QStringLiteral("YZ"));
        if (bag.contains(QStringLiteral("normal"))) spec.normal = bag.vec3Or(QStringLiteral("normal"), Eigen::Vector3d::UnitX());
        else if (planeName.compare(QLatin1String("XZ"), Qt::CaseInsensitive) == 0) spec.normal = Eigen::Vector3d::UnitY();
        else if (planeName.compare(QLatin1String("XY"), Qt::CaseInsensitive) == 0) spec.normal = Eigen::Vector3d::UnitZ();
        else spec.normal = Eigen::Vector3d::UnitX();
        const QString mode = bag.stringOr(QStringLiteral("mode"), QStringLiteral("MirrorDuplicate"));
        spec.mode = (mode.compare(QLatin1String("InternalSymmetry"), Qt::CaseInsensitive) == 0)
            ? SubDCore::SymmetryMode::InternalSymmetry : SubDCore::SymmetryMode::MirrorDuplicate;
        spec.weldToleranceMm = bag.lengthOr(QStringLiteral("weldToleranceMm"), 0.50);
        spec.lockG1Tangent = bag.boolOr(QStringLiteral("lockG1Tangent"), true);

        const auto symRes = SubDCore::SubDSymmetryOps::applyLiveSymmetry(sf->cage(), spec);
        if (!symRes.ok) { if (errorOut) *errorOut = QString::fromStdString(symRes.errorMessage); return false; }
        sf->setSymmetryPlane(spec);
        if (spec.mode == SubDCore::SymmetryMode::InternalSymmetry) {
            sf->setCage(symRes.symmetricCage);
        }
        sf->setDirty(true);
        doc.markDirty(sf->id());
        return true;
    }

    // 8. surface.flatten_pad
    if (domainTypeId == QLatin1String("surface.flatten_pad")) {
        auto* sf = resolveSubDFeature(doc, bag);
        if (!sf) { if (errorOut) *errorOut = QStringLiteral("surface.flatten_pad: SubDSurfaceFeature not found."); return false; }
        std::vector<int> faceIdx = bag.objectListOr(QStringLiteral("faceIndices"));
        if (faceIdx.empty()) {
            const Eigen::Vector3d rc = bag.vec3Or(QStringLiteral("regionCenter"), Eigen::Vector3d::Zero());
            const double rad = bag.lengthOr(QStringLiteral("regionRadiusMm"), 35.0);
            const auto& verts = sf->cage().vertices();
            const auto& faces = sf->cage().faces();
            for (int fi = 0; fi < static_cast<int>(faces.size()); ++fi) {
                Eigen::Vector3d cen = Eigen::Vector3d::Zero();
                for (int vi : faces[static_cast<size_t>(fi)]) cen += verts[static_cast<size_t>(vi)];
                if (!faces[static_cast<size_t>(fi)].empty()) cen /= static_cast<double>(faces[static_cast<size_t>(fi)].size());
                if ((cen - rc).head<2>().norm() <= rad) faceIdx.push_back(fi);
            }
            if (faceIdx.empty() && !faces.empty()) faceIdx.push_back(static_cast<int>(faces.size() / 2ULL));
        }
        SubDCore::FlattenOptions fOpts;
        const QString mode = bag.stringOr(QStringLiteral("mode"), QStringLiteral("BestFit"));
        if (mode.compare(QLatin1String("WorldX"), Qt::CaseInsensitive) == 0) fOpts.mode = SubDCore::FlattenPlaneMode::WorldX;
        else if (mode.compare(QLatin1String("WorldY"), Qt::CaseInsensitive) == 0) fOpts.mode = SubDCore::FlattenPlaneMode::WorldY;
        else if (mode.compare(QLatin1String("WorldZ"), Qt::CaseInsensitive) == 0) fOpts.mode = SubDCore::FlattenPlaneMode::WorldZ;
        else if (mode.compare(QLatin1String("ExplicitPlane"), Qt::CaseInsensitive) == 0) fOpts.mode = SubDCore::FlattenPlaneMode::ExplicitPlane;
        fOpts.planeOrigin = bag.vec3Or(QStringLiteral("planeOrigin"), Eigen::Vector3d::Zero());
        fOpts.planeNormal = bag.vec3Or(QStringLiteral("planeNormal"), Eigen::Vector3d::UnitZ());
        fOpts.tagAsSubDFlatPad = bag.boolOr(QStringLiteral("tagAsSubDFlatPad"), true);

        const auto fRes = SubDCore::SubDTopologyOps::flattenToPlane(sf->mutableCage(), faceIdx, fOpts);
        if (!fRes.ok) { if (errorOut) *errorOut = QString::fromStdString(fRes.errorMessage); return false; }
        sf->setDirty(true);
        doc.markDirty(sf->id());
        return true;
    }

    bool handledBRep = false;
    const bool okBRep = executeSurfaceBRepDomainOp(ws, domainTypeId, name, bag, outCreatedPartFeatureIds, errorOut, handledBRep);
    if (handledBRep) return okBRep;

    bool handledWave2 = false;
    const bool okWave2 = executeSurfaceWave2DomainOp(ws, domainTypeId, name, bag, outCreatedPartFeatureIds, errorOut, handledWave2);
    if (handledWave2) return okWave2;

    if (errorOut) *errorOut = QStringLiteral("Unsupported Surface WorkspaceDomainOp '%1'").arg(domainTypeId);
    return false;
}

} // namespace TubeCAD::Workspace::detail
