// libs/TubeCAD.Workspace/src/WebSceneOverlayAndCodec.cpp
// Layer 2 SK2D / DATM / SLOD Section Builders & TCMS v1 Packet Assembler (ZERO VTK/QtGui).
#include <TubeCAD/Workspace/WebSceneTessellator.h>
#include "WebSceneTessellatorInternal.h"

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Scan/GridLodBuilder.h>
#include <TubeCAD/Scan/LiveSectionSlicer.h>
#include <TubeCAD/Scan/ScanPrepOps.h>

#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>

#include <Eigen/Geometry>

#include <set>

namespace TubeCAD::Workspace::detail {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kProfileNormalLiftMm = 0.05;

} // namespace

QByteArray buildSk2dSectionPayload(const CadWorkspaceDocument& ws,
                                   StringPoolBuilder& strPool,
                                   SceneBoundsAccumulator& bounds,
                                   std::uint32_t& outSketchCount,
                                   bool fast2dProfilesOnly)
{
    const Model::PartDocument& part = ws.partDocument();
    const auto sketches = part.sketches();
    outSketchCount = static_cast<std::uint32_t>(sketches.size());

    std::vector<TcmsSketchHeader> skHeaders;
    std::vector<TcmsSketchEntityRecord> entRecs;
    std::vector<float> segPos, profVerts;
    std::vector<TcmsSketchPointRecord> ptRecs;
    std::vector<TcmsSketchProfileRecord> profRecs;
    std::vector<std::uint32_t> profIndices;
    skHeaders.reserve(sketches.size());

    for (Model::Sketch* sk : sketches) {
        if (!sk) continue;
        const Geometry::Plane& pln = sk->plane();
        const Geometry::Point3 o = pln.origin();
        const Geometry::Vector3 n = pln.normal().normalized();
        const Geometry::Vector3 uAx = pln.xAxis().normalized();
        const Geometry::Vector3 vAx = pln.yAxis().normalized();

        const bool consumed = part.isSketchUsedByFeature(sk);
        const bool hasConflict = !sk->conflictingConstraintIds().empty();
        const bool hostStale = (sk->hostSupportState() != Model::TopoRefState::Valid);

        TcmsSketchHeader sh{};
        sh.sketchId = sk->id();
        sh.nameStrId = strPool.intern(sk->name().isEmpty() ? QStringLiteral("Sketch%1").arg(sk->id()) : sk->name());
        sh.dof = sk->degreesOfFreedom();
        sh.statusFlags = (consumed ? 0U : 1U) | (consumed ? 2U : 0U) | (hasConflict ? 4U : 0U) | (hostStale ? 8U : 0U);
        sh.origin[0] = static_cast<float>(o.x()); sh.origin[1] = static_cast<float>(o.y()); sh.origin[2] = static_cast<float>(o.z());
        sh.normal[0] = static_cast<float>(n.x()); sh.normal[1] = static_cast<float>(n.y()); sh.normal[2] = static_cast<float>(n.z());
        sh.uAxis[0] = static_cast<float>(uAx.x()); sh.uAxis[1] = static_cast<float>(uAx.y()); sh.uAxis[2] = static_cast<float>(uAx.z());
        sh.vAxis[0] = static_cast<float>(vAx.x()); sh.vAxis[1] = static_cast<float>(vAx.y()); sh.vAxis[2] = static_cast<float>(vAx.z());
        skHeaders.push_back(sh);

        const Geometry::Point3 origW = pln.toWorld3D(0.0, 0.0);
        ptRecs.push_back({sk->id(), 0, {
            static_cast<float>(origW.x()), static_cast<float>(origW.y()), static_cast<float>(origW.z())}});

        std::set<int> conflictCids(sk->conflictingConstraintIds().begin(), sk->conflictingConstraintIds().end());
        auto pushSeg2D = [&](double u0, double v0, double u1, double v1) {
            const Geometry::Point3 pa = pln.toWorld3D(u0, v0);
            const Geometry::Point3 pb = pln.toWorld3D(u1, v1);
            const float ax = static_cast<float>(pa.x()), ay = static_cast<float>(pa.y()), az = static_cast<float>(pa.z());
            const float bx = static_cast<float>(pb.x()), by = static_cast<float>(pb.y()), bz = static_cast<float>(pb.z());
            segPos.insert(segPos.end(), {ax, ay, az, bx, by, bz});
            bounds.expand(ax, ay, az);
            bounds.expand(bx, by, bz);
        };

        for (Model::ISketchEntity* ent : sk->entities()) {
            if (!ent) continue;
            bool entConflict = false;
            for (int cid : ent->constraints()) {
                if (conflictCids.count(cid) != 0ULL) { entConflict = true; break; }
            }
            const bool fullDef = sk->isFullyConstrained() || ent->isFullyConstrained();

            if (ent->type() == Model::SketchEntityType::Point) {
                const auto* pt = static_cast<const Model::SketchPoint*>(ent);
                const Geometry::Point3 wp = pln.toWorld3D(pt->x(), pt->y());
                ptRecs.push_back({sk->id(), pt->id(), {
                    static_cast<float>(wp.x()), static_cast<float>(wp.y()), static_cast<float>(wp.z())}});
                continue;
            }

            TcmsSketchEntityRecord er{};
            er.sketchId = sk->id();
            er.entityId = ent->id();
            er.flags = (ent->isConstruction() ? 1U : 0U) | (entConflict ? 2U : 0U) | (fullDef ? 4U : 0U);
            er.firstSegment = static_cast<std::uint32_t>(segPos.size() / 6ULL);
            er.rgba8Color = entConflict ? 0xEF4444FFU
                          : (ent->isConstruction() ? 0xF59E0BFFU
                          : (fullDef ? 0x1E293BFFU : 0x2563EBFFU));

            if (ent->type() == Model::SketchEntityType::Line) {
                er.kind = 1U;
                const auto* ln = static_cast<const Model::SketchLine*>(ent);
                if (ln->startPoint() && ln->endPoint()) {
                    pushSeg2D(ln->startPoint()->x(), ln->startPoint()->y(), ln->endPoint()->x(), ln->endPoint()->y());
                    er.segmentCount = 1U;
                }
            } else if (ent->type() == Model::SketchEntityType::Circle) {
                er.kind = 2U;
                const auto* cir = static_cast<const Model::SketchCircle*>(ent);
                if (cir->center() && cir->radius() > 1e-6) {
                    constexpr int kCircleSegs = 48;
                    const double cx = cir->center()->x(), cy = cir->center()->y(), r = cir->radius();
                    for (int k = 0; k < kCircleSegs; ++k) {
                        const double a0 = 2.0 * kPi * (static_cast<double>(k) / kCircleSegs);
                        const double a1 = 2.0 * kPi * (static_cast<double>(k + 1) / kCircleSegs);
                        pushSeg2D(cx + r * std::cos(a0), cy + r * std::sin(a0), cx + r * std::cos(a1), cy + r * std::sin(a1));
                    }
                    er.segmentCount = kCircleSegs;
                }
            } else if (ent->type() == Model::SketchEntityType::Arc) {
                er.kind = 3U;
                const auto* arc = static_cast<const Model::SketchArc*>(ent);
                if (arc->center() && arc->startPoint() && arc->endPoint() && arc->radius() > 1e-6) {
                    const double cx = arc->center()->x(), cy = arc->center()->y(), r = arc->radius();
                    const double aStart = arc->startAngle(), sweep = arc->sweepAngle();
                    const int nSeg = std::clamp(static_cast<int>(std::ceil(sweep / (kPi / 24.0))), 4, 64);
                    for (int k = 0; k < nSeg; ++k) {
                        const double a0 = aStart + sweep * (static_cast<double>(k) / nSeg);
                        const double a1 = aStart + sweep * (static_cast<double>(k + 1) / nSeg);
                        pushSeg2D(cx + r * std::cos(a0), cy + r * std::sin(a0), cx + r * std::cos(a1), cy + r * std::sin(a1));
                    }
                    er.segmentCount = static_cast<std::uint32_t>(nSeg);
                }
            } else {
                continue;
            }
            entRecs.push_back(er);
        }

        const auto profiles = sk->closedProfiles();
        for (std::size_t pIdx = 0; pIdx < profiles.size(); ++pIdx) {
            TcmsSketchProfileRecord pr{sk->id(), static_cast<std::int32_t>(pIdx),
                                       static_cast<std::uint32_t>(profIndices.size() / 3ULL), 0U};
            bool meshedViaOcct = false;
            if (!fast2dProfilesOnly) {
                try {
                    const TopoDS_Face pFace = sk->toFaceForProfile(static_cast<int>(pIdx));
                    if (!pFace.IsNull()) {
                        BRepMesh_IncrementalMesh fm(pFace, 0.25, Standard_False, 0.25, Standard_False);
                        (void)fm;
                        TopLoc_Location fLoc;
                        const Handle(Poly_Triangulation)& fTri = BRep_Tool::Triangulation(pFace, fLoc);
                        if (!fTri.IsNull() && fTri->HasGeometry()) {
                            const auto baseV = static_cast<std::uint32_t>(profVerts.size() / 3ULL);
                            const bool hasLoc = !fLoc.IsIdentity();
                            const gp_Trsf trsf = hasLoc ? fLoc.Transformation() : gp_Trsf();
                            const bool rev = (pFace.Orientation() == TopAbs_REVERSED);
                            for (int v = 1; v <= fTri->NbNodes(); ++v) {
                                const gp_Pnt wp = hasLoc ? fTri->Node(v).Transformed(trsf) : fTri->Node(v);
                                const auto uv2 = pln.toLocal2D(Geometry::Point3(wp));
                                const Geometry::Point3 lifted = pln.toWorld3D(uv2.first, uv2.second) + n * kProfileNormalLiftMm;
                                profVerts.insert(profVerts.end(), {
                                    static_cast<float>(lifted.x()), static_cast<float>(lifted.y()), static_cast<float>(lifted.z())});
                            }
                            for (int t = 1; t <= fTri->NbTriangles(); ++t) {
                                int i1 = 0, i2 = 0, i3 = 0;
                                fTri->Triangle(t).Get(i1, i2, i3);
                                if (rev) std::swap(i2, i3);
                                profIndices.insert(profIndices.end(), {
                                    baseV + static_cast<std::uint32_t>(i1 - 1),
                                    baseV + static_cast<std::uint32_t>(i2 - 1),
                                    baseV + static_cast<std::uint32_t>(i3 - 1)});
                                ++pr.triCount;
                            }
                            meshedViaOcct = (pr.triCount > 0U);
                        }
                    }
                } catch (const Standard_Failure&) {}
            }

            if (!meshedViaOcct && profiles[pIdx].outerPolygon2D.size() >= 3ULL) {
                std::vector<Eigen::Vector2d> bridgedVerts2D;
                std::vector<std::uint32_t> localTris;
                if (WebSceneTessellator::triangulatePolygonWithHoles2D(
                        profiles[pIdx].outerPolygon2D, profiles[pIdx].innerPolygons2D, bridgedVerts2D, localTris)) {
                    const auto baseV = static_cast<std::uint32_t>(profVerts.size() / 3ULL);
                    for (const auto& uv : bridgedVerts2D) {
                        const Geometry::Point3 lifted = pln.toWorld3D(uv.x(), uv.y()) + n * kProfileNormalLiftMm;
                        profVerts.insert(profVerts.end(), {
                            static_cast<float>(lifted.x()), static_cast<float>(lifted.y()), static_cast<float>(lifted.z())});
                    }
                    for (std::uint32_t li : localTris) profIndices.push_back(baseV + li);
                    pr.triCount = static_cast<std::uint32_t>(localTris.size() / 3ULL);
                }
            }
            profRecs.push_back(pr);
        }
    }

    TcmsSk2dHeader hdr{
        static_cast<std::uint32_t>(skHeaders.size()),
        static_cast<std::uint32_t>(entRecs.size()),
        static_cast<std::uint32_t>(segPos.size() / 6ULL),
        static_cast<std::uint32_t>(ptRecs.size()),
        static_cast<std::uint32_t>(profRecs.size()),
        static_cast<std::uint32_t>(profVerts.size() / 3ULL),
        static_cast<std::uint32_t>(profIndices.size() / 3ULL),
        0U
    };
    outSketchCount = hdr.sketchCount;

    QByteArray out;
    appendPod(out, hdr);
    appendPodVector(out, skHeaders);
    appendPodVector(out, entRecs);
    appendPodVector(out, segPos);
    appendPodVector(out, ptRecs);
    appendPodVector(out, profRecs);
    appendPodVector(out, profVerts);
    appendPodVector(out, profIndices);
    return out;
}

QByteArray buildDatmSectionPayload(const CadWorkspaceDocument& ws,
                                   StringPoolBuilder& strPool,
                                   std::uint32_t& outItemCount)
{
    const auto& rPlanes = ws.partDocument().referencePlanes();
    const auto& dPoints = ws.scanState().datumPoints;
    const auto& dAxes = ws.scanState().datumAxes;

    std::vector<TcmsPlaneRecord> planeRecs;
    planeRecs.reserve(rPlanes.size());
    for (const auto& rp : rPlanes) {
        const auto o = rp.plane.origin();
        const auto n = rp.plane.normal().normalized();
        const auto u = rp.plane.xAxis().normalized();
        const auto v = rp.plane.yAxis().normalized();
        TcmsPlaneRecord pr{};
        pr.planeId = rp.id;
        pr.nameStrId = strPool.intern(rp.name);
        pr.flags = (rp.isVisible ? 1U : 0U) | (rp.isDefault ? 2U : 0U);
        pr.halfExtentMm = 100.0f;
        pr.origin[0] = static_cast<float>(o.x()); pr.origin[1] = static_cast<float>(o.y()); pr.origin[2] = static_cast<float>(o.z());
        pr.normal[0] = static_cast<float>(n.x()); pr.normal[1] = static_cast<float>(n.y()); pr.normal[2] = static_cast<float>(n.z());
        pr.uAxis[0] = static_cast<float>(u.x()); pr.uAxis[1] = static_cast<float>(u.y()); pr.uAxis[2] = static_cast<float>(u.z());
        pr.vAxis[0] = static_cast<float>(v.x()); pr.vAxis[1] = static_cast<float>(v.y()); pr.vAxis[2] = static_cast<float>(v.z());
        planeRecs.push_back(pr);
    }

    std::vector<TcmsDatumPointRecord> ptRecs;
    ptRecs.reserve(dPoints.size());
    for (const auto& dp : dPoints) {
        ptRecs.push_back({strPool.intern(dp.name), dp.visible ? 1U : 0U, {
            static_cast<float>(dp.position.x()), static_cast<float>(dp.position.y()), static_cast<float>(dp.position.z())}});
    }

    std::vector<TcmsDatumAxisRecord> axRecs;
    axRecs.reserve(dAxes.size());
    for (const auto& da : dAxes) {
        axRecs.push_back({strPool.intern(da.name), da.visible ? 1U : 0U,
            {static_cast<float>(da.p1.x()), static_cast<float>(da.p1.y()), static_cast<float>(da.p1.z())},
            {static_cast<float>(da.p2.x()), static_cast<float>(da.p2.y()), static_cast<float>(da.p2.z())}});
    }

    std::uint32_t liveLoops = 0U;
    std::vector<float> liveSegs;
    if (ws.scanState().liveSectionActive && ws.rawScanMesh() && ws.scanBvh()) {
        const auto& xf = ws.scanState().transform;
        const Eigen::Vector3d rawOrig = xf.worldToRaw(ws.scanState().liveSectionOrigin);
        const Eigen::Vector3d rawNorm =
            (xf.worldMatrix().block<3, 3>(0, 0).transpose() * ws.scanState().liveSectionNormal).normalized();
        Scan::ScanBvh::QueryFilter qf;
        if (ws.scanState().cropActive && ws.scanState().cropBox.valid) qf.cropBox = &ws.scanState().cropBox;
        if (!ws.scanState().hiddenTriangleFlags.empty()) qf.hiddenFlags = &ws.scanState().hiddenTriangleFlags;
        const auto sres = Scan::sliceMeshWithPlane(*ws.rawScanMesh(), *ws.scanBvh(), rawOrig, rawNorm, &qf);
        if (sres.valid) {
            liveLoops = static_cast<std::uint32_t>(sres.polylines.size());
            for (const auto& pl : sres.polylines) {
                if (pl.points3D.size() < 2ULL) continue;
                const std::size_t nPts = pl.points3D.size();
                for (std::size_t k = 0; k + 1ULL < nPts; ++k) {
                    const Eigen::Vector3d wa = xf.rawToWorld(pl.points3D[k]);
                    const Eigen::Vector3d wb = xf.rawToWorld(pl.points3D[k + 1ULL]);
                    liveSegs.insert(liveSegs.end(), {
                        static_cast<float>(wa.x()), static_cast<float>(wa.y()), static_cast<float>(wa.z()),
                        static_cast<float>(wb.x()), static_cast<float>(wb.y()), static_cast<float>(wb.z())});
                }
                if (pl.closed && nPts >= 3ULL) {
                    const Eigen::Vector3d wa = xf.rawToWorld(pl.points3D.back());
                    const Eigen::Vector3d wb = xf.rawToWorld(pl.points3D.front());
                    liveSegs.insert(liveSegs.end(), {
                        static_cast<float>(wa.x()), static_cast<float>(wa.y()), static_cast<float>(wa.z()),
                        static_cast<float>(wb.x()), static_cast<float>(wb.y()), static_cast<float>(wb.z())});
                }
            }
        }
    }

    TcmsDatmHeader dh{
        static_cast<std::uint32_t>(planeRecs.size()),
        static_cast<std::uint32_t>(ptRecs.size()),
        static_cast<std::uint32_t>(axRecs.size()),
        liveLoops,
        static_cast<std::uint32_t>(liveSegs.size() / 6ULL)
    };
    outItemCount = dh.planeCount + dh.datumPointCount + dh.datumAxisCount;

    QByteArray out;
    appendPod(out, dh);
    appendPodVector(out, planeRecs);
    appendPodVector(out, ptRecs);
    appendPodVector(out, axRecs);
    appendPodVector(out, liveSegs);
    return out;
}

QByteArray buildSlodSectionPayload(const CadWorkspaceDocument& ws,
                                   std::uint32_t targetMaxTriangles,
                                   SceneBoundsAccumulator& bounds,
                                   std::uint32_t& outLodTriCount)
{
    outLodTriCount = 0U;
    const auto raw = ws.rawScanMesh();
    if (!raw || raw->empty()) return {};

    const std::uint32_t maxTris = std::max(1000U, targetMaxTriangles);
    const bool hasFilter = (ws.scanState().cropActive && ws.scanState().cropBox.valid) ||
                           !ws.scanState().hiddenTriangleFlags.empty();
    Scan::DisplayLodMesh lod = hasFilter
        ? Scan::buildFilteredLod(
              *raw, ws.scanBvh().get(),
              (ws.scanState().cropActive && ws.scanState().cropBox.valid) ? &ws.scanState().cropBox : nullptr,
              ws.scanState().hiddenTriangleFlags.empty() ? nullptr : &ws.scanState().hiddenTriangleFlags,
              maxTris)
        : Scan::GridLodBuilder::build(*raw, maxTris);

    const auto vCount = static_cast<std::uint32_t>(lod.vertices.size() / 3ULL);
    const auto tCount = static_cast<std::uint32_t>(lod.indices.size() / 3ULL);
    outLodTriCount = tCount;

    std::vector<float> lodNormals(static_cast<std::size_t>(vCount) * 3ULL, 0.0f);
    for (std::uint32_t t = 0; t < tCount; ++t) {
        const std::uint32_t i0 = lod.indices[t * 3U + 0U];
        const std::uint32_t i1 = lod.indices[t * 3U + 1U];
        const std::uint32_t i2 = lod.indices[t * 3U + 2U];
        if (i0 >= vCount || i1 >= vCount || i2 >= vCount) continue;
        const float* p0 = &lod.vertices[i0 * 3U];
        const float* p1 = &lod.vertices[i1 * 3U];
        const float* p2 = &lod.vertices[i2 * 3U];
        const float e1x = p1[0] - p0[0], e1y = p1[1] - p0[1], e1z = p1[2] - p0[2];
        const float e2x = p2[0] - p0[0], e2y = p2[1] - p0[1], e2z = p2[2] - p0[2];
        const float nx = e1y * e2z - e1z * e2y;
        const float ny = e1z * e2x - e1x * e2z;
        const float nz = e1x * e2y - e1y * e2x;
        for (std::uint32_t vi : {i0, i1, i2}) {
            lodNormals[vi * 3U + 0U] += nx;
            lodNormals[vi * 3U + 1U] += ny;
            lodNormals[vi * 3U + 2U] += nz;
        }
    }
    for (std::uint32_t v = 0; v < vCount; ++v) {
        float* n = &lodNormals[v * 3U];
        const float l2 = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];
        if (l2 > 1e-24f) {
            const float inv = 1.0f / std::sqrt(l2);
            n[0] *= inv; n[1] *= inv; n[2] *= inv;
        } else {
            n[0] = 0.0f; n[1] = 0.0f; n[2] = 1.0f;
        }
    }

    const Eigen::Matrix4d wMat = ws.scanState().transform.worldMatrix();
    if (lod.bounds.valid) {
        for (int mask = 0; mask < 8; ++mask) {
            const Eigen::Vector3d rc(
                (mask & 1) ? lod.bounds.max[0] : lod.bounds.min[0],
                (mask & 2) ? lod.bounds.max[1] : lod.bounds.min[1],
                (mask & 4) ? lod.bounds.max[2] : lod.bounds.min[2]);
            const Eigen::Vector3d wc = ws.scanState().transform.rawToWorld(rc);
            bounds.expand(static_cast<float>(wc.x()), static_cast<float>(wc.y()), static_cast<float>(wc.z()));
        }
    }

    TcmsSlodHeader sh{};
    sh.sourceTriangleCount = raw->triangleCount();
    sh.contentDigest64 = raw->contentDigest64();
    sh.lodVertexCount = vCount;
    sh.lodTriangleCount = tCount;
    sh.cellSizeMm = lod.cellSizeMm;
    sh.wasDecimated = lod.wasDecimated ? 1U : 0U;
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            sh.scanTransformColMajor4x4[col * 4 + row] = static_cast<float>(wMat(row, col));
        }
    }

    QByteArray out;
    appendPod(out, sh);
    appendPodVector(out, lod.vertices);
    appendPodVector(out, lodNormals);
    appendPodVector(out, lod.indices);
    return out;
}

QByteArray assembleTcmsPacketV1(std::uint32_t headerFlags,
                                std::uint64_t rpcRequestId,
                                const QString& workspaceStateHashHex,
                                const SceneBoundsAccumulator& bounds,
                                const std::vector<RawSectionBlock>& sections)
{
    if (sections.size() > kMaxTcmsSections) return {};
    const std::size_t dirEnd = sizeof(TcmsHeaderV1) + sections.size() * sizeof(TcmsSectionEntry);

    std::size_t totalBytes = dirEnd;
    std::vector<TcmsSectionEntry> dir(sections.size());
    for (std::size_t i = 0; i < sections.size(); ++i) {
        totalBytes = alignUp8(totalBytes);
        const auto payloadLen = static_cast<std::size_t>(sections[i].payload.size());
        if (totalBytes + payloadLen > kMaxTcmsPacketBytes) return {};
        std::memcpy(dir[i].fourCC, sections[i].fourCC, 4);
        dir[i].itemCount = sections[i].itemCount;
        dir[i].byteOffset = static_cast<std::uint32_t>(totalBytes);
        dir[i].byteLength = static_cast<std::uint32_t>(payloadLen);
        totalBytes = alignUp8(totalBytes + payloadLen);
    }
    if (totalBytes > kMaxTcmsPacketBytes) return {};

    bool hashOk = false;
    const std::uint64_t hash64 = workspaceStateHashHex.left(16).toULongLong(&hashOk, 16);

    TcmsHeaderV1 hdr{};
    hdr.flags = headerFlags;
    hdr.sectionCount = static_cast<std::uint32_t>(sections.size());
    hdr.totalByteLength = static_cast<std::uint64_t>(totalBytes);
    hdr.rpcRequestId = rpcRequestId;
    hdr.workspaceStateHash64 = hashOk ? hash64 : 0ULL;
    for (int k = 0; k < 3; ++k) {
        hdr.sceneBBoxMinMm[k] = bounds.bmin[k];
        hdr.sceneBBoxMaxMm[k] = bounds.bmax[k];
    }

    QByteArray pkt;
    pkt.reserve(static_cast<qsizetype>(totalBytes));
    appendPod(pkt, hdr);
    appendPodVector(pkt, dir);
    for (const auto& sec : sections) {
        padZeroTo8(pkt);
        pkt.append(sec.payload);
        padZeroTo8(pkt);
    }
    return pkt;
}

} // namespace TubeCAD::Workspace::detail
