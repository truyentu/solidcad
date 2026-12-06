// libs/TubeCAD.Workspace/src/CpuOrthoIdShader.cpp
// Layer 2 Pure-CPU 2x2 Orthographic Z-Buffer + Face/Body ID-Buffer Shader & Visibility-Exact Set-of-Mark (AD-04, 0 OpenGL/VTK/QtGui).
#include <TubeCAD/Workspace/CpuOrthoIdShader.h>
#include "CpuOrthoRoiHelpers.h"
#include "PngAndFontCodec.h"

#include <TubeCAD/Model/Core/ViewOrientationMath.h>
#include <Eigen/Geometry>

#include <BRepAdaptor_Curve.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

namespace TubeCAD::Workspace {

namespace {

using detail::OrthoEntityMeta;
using detail::OrthoFaceMeta;
using detail::OrthoRasterEdge;
using detail::OrthoRasterTri;

void buildSceneMeshAndEdges(const CadWorkspaceDocument& ws,
                            const BRepTopologyReport& topo,
                            double deflectionMm,
                            std::vector<OrthoRasterTri>& outTris,
                            std::vector<OrthoRasterEdge>& outEdges,
                            std::vector<OrthoFaceMeta>& outFaces,
                            std::vector<OrthoEntityMeta>& outEntities,
                            Eigen::Vector3d& outBMin,
                            Eigen::Vector3d& outBMax)
{
    outTris.clear();
    outEdges.clear();
    outFaces.clear();
    outEntities.clear();
    outBMin = Eigen::Vector3d::Constant(std::numeric_limits<double>::infinity());
    outBMax = Eigen::Vector3d::Constant(-std::numeric_limits<double>::infinity());

    auto lookupShapeForEntity = [&](const BodyWingedGraph& ent) -> TopoDS_Shape {
        if (ent.isSheetMetal) {
            if (const auto* sp = ws.sheetMetalAssembly().findPartById(ent.objectId)) return sp->foldedShape;
        } else if (ent.isTubeMember) {
            if (const auto* tm = ws.tubeAssembly().member(ent.objectId)) return tm->activeShape();
        } else {
            if (const auto* br = ws.partDocument().bodyRegistry().findBody(ent.objectId)) return br->shape;
        }
        return TopoDS_Shape();
    };

    for (std::size_t eIdx = 0; eIdx < topo.entities.size(); ++eIdx) {
        const BodyWingedGraph& ent = topo.entities[eIdx];
        const TopoDS_Shape shape = lookupShapeForEntity(ent);
        if (shape.IsNull()) continue;

        outEntities.push_back({ent.handle, ent.isTubeMember});
        const int baseFaceGlobal = static_cast<int>(outFaces.size());
        for (const auto& fn : ent.faces) {
            outFaces.push_back({fn.id, static_cast<int>(eIdx), fn.areaMm2, fn.centroidMm});
        }

        try {
            // Re-mesh if requested deflection is finer than existing triangulation
            BRepMesh_IncrementalMesh mesher(shape, std::max(0.02, deflectionMm), Standard_False, 0.25, Standard_False);
            (void)mesher;
        } catch (const Standard_Failure&) {
        }

        TopTools_IndexedMapOfShape faceMap;
        TopExp::MapShapes(shape, TopAbs_FACE, faceMap);
        for (int fi = 1; fi <= faceMap.Extent(); ++fi) {
            const TopoDS_Face f = TopoDS::Face(faceMap(fi));
            TopLoc_Location loc;
            const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(f, loc);
            if (tri.IsNull() || tri->NbTriangles() <= 0) continue;

            Eigen::Vector3d sumC = Eigen::Vector3d::Zero();
            double sumA = 0.0;
            const gp_Trsf trsf = loc.Transformation();
            for (int t = 1; t <= tri->NbTriangles(); ++t) {
                int n1 = 0, n2 = 0, n3 = 0;
                tri->Triangle(t).Get(n1, n2, n3);
                const gp_Pnt p1 = tri->Node(n1).Transformed(trsf);
                const gp_Pnt p2 = tri->Node(n2).Transformed(trsf);
                const gp_Pnt p3 = tri->Node(n3).Transformed(trsf);
                const Eigen::Vector3d a(p1.X(), p1.Y(), p1.Z());
                const Eigen::Vector3d b(p2.X(), p2.Y(), p2.Z());
                const Eigen::Vector3d c(p3.X(), p3.Y(), p3.Z());
                const double ta = 0.5 * (b - a).cross(c - a).norm();
                sumA += ta;
                sumC += ta * ((a + b + c) / 3.0);
            }
            if (sumA > 1e-9) sumC /= sumA;

            int matchedLocalIdx = 0;
            double bestErr = 1e18;
            for (std::size_t k = 0; k < ent.faces.size(); ++k) {
                const double err = (ent.faces[k].centroidMm - sumC).norm() + std::abs(ent.faces[k].areaMm2 - sumA) * 0.02;
                if (err < bestErr) { bestErr = err; matchedLocalIdx = static_cast<int>(k); }
            }
            const int globalFaceId = baseFaceGlobal + matchedLocalIdx;

            const bool rev = (f.Orientation() == TopAbs_REVERSED);
            for (int t = 1; t <= tri->NbTriangles(); ++t) {
                int i1 = 0, i2 = 0, i3 = 0;
                tri->Triangle(t).Get(i1, i2, i3);
                if (rev) std::swap(i2, i3);
                const gp_Pnt p1 = tri->Node(i1).Transformed(trsf);
                const gp_Pnt p2 = tri->Node(i2).Transformed(trsf);
                const gp_Pnt p3 = tri->Node(i3).Transformed(trsf);
                const Eigen::Vector3d v0(p1.X(), p1.Y(), p1.Z());
                const Eigen::Vector3d v1(p2.X(), p2.Y(), p2.Z());
                const Eigen::Vector3d v2(p3.X(), p3.Y(), p3.Z());
                Eigen::Vector3d fn = (v1 - v0).cross(v2 - v0);
                const double fnLen = fn.norm();
                if (fnLen <= 1e-12) continue;
                fn /= fnLen;

                outBMin = outBMin.cwiseMin(v0).cwiseMin(v1).cwiseMin(v2);
                outBMax = outBMax.cwiseMax(v0).cwiseMax(v1).cwiseMax(v2);
                outTris.push_back({v0, v1, v2, fn, globalFaceId, static_cast<int>(eIdx), ent.isTubeMember});
            }
        }

        TopTools_IndexedMapOfShape edgeMap;
        TopExp::MapShapes(shape, TopAbs_EDGE, edgeMap);
        for (int ei = 1; ei <= edgeMap.Extent(); ++ei) {
            const TopoDS_Edge edge = TopoDS::Edge(edgeMap(ei));
            if (edge.IsNull() || BRep_Tool::Degenerated(edge)) continue;
            try {
                BRepAdaptor_Curve crv(edge);
                const double u0 = crv.FirstParameter(), u1 = crv.LastParameter();
                if (!std::isfinite(u0) || !std::isfinite(u1) || std::abs(u1 - u0) <= 1e-7) continue;
                const gp_Pnt pm = crv.Value(0.5 * (u0 + u1));
                const Eigen::Vector3d midPt(pm.X(), pm.Y(), pm.Z());

                QString bestEdgeHandle;
                QStringList bestAdjFaces;
                double bestD = 1e9;
                for (const auto& en : ent.edges) {
                    const double d = (en.samplePointMm - midPt).norm();
                    if (d < bestD) { bestD = d; bestEdgeHandle = en.id; bestAdjFaces = en.adjacentFaceIds; }
                }

                OrthoRasterEdge re;
                re.handle = bestEdgeHandle;
                re.entityIdx = static_cast<int>(eIdx);
                for (std::size_t k = 0; k < ent.faces.size(); ++k) {
                    if (bestAdjFaces.contains(ent.faces[k].id)) {
                        if (re.adjFace0 < 0) re.adjFace0 = baseFaceGlobal + static_cast<int>(k);
                        else if (re.adjFace1 < 0) re.adjFace1 = baseFaceGlobal + static_cast<int>(k);
                    }
                }
                const int nSeg = (crv.GetType() == GeomAbs_Line) ? 4 : 28;
                re.polyline.reserve(static_cast<std::size_t>(nSeg + 1));
                for (int s = 0; s <= nSeg; ++s) {
                    const gp_Pnt p = crv.Value(u0 + (u1 - u0) * (static_cast<double>(s) / nSeg));
                    re.polyline.emplace_back(p.X(), p.Y(), p.Z());
                }
                outEdges.push_back(std::move(re));
            } catch (const Standard_Failure&) {
            }
        }
    }
}

} // namespace

bool CpuOrthoRenderReport::verifyDecodedPng(int* outWidth,
                                            int* outHeight,
                                            int* outNonBackgroundPixels) const
{
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgb;
    if (!detail::decodePngToRgb888(pngBytes, w, h, rgb)) return false;
    if (outWidth) *outWidth = w;
    if (outHeight) *outHeight = h;
    if (outNonBackgroundPixels) {
        int nonBg = 0;
        for (std::size_t i = 0; i + 2 < rgb.size(); i += 3) {
            if (rgb[i] != 15U || rgb[i + 1] != 23U || rgb[i + 2] != 42U) ++nonBg;
        }
        *outNonBackgroundPixels = nonBg;
    }
    return true;
}

CpuOrthoRenderReport CpuOrthoIdShader::renderQuadSheet(
    const CadWorkspaceDocument& ws,
    const QString& outputPngPath,
    const OrthoRenderOptions& opts,
    const BRepTopologyReport* precomputedTopo)
{
    const auto t0 = std::chrono::steady_clock::now();
    CpuOrthoRenderReport rep;

    const int imgSize = std::clamp(opts.imageSizePx, 256, 4096);
    const int half = imgSize / 2;
    rep.width = imgSize;
    rep.height = imgSize;

    BRepTopologyReport localTopo;
    const BRepTopologyReport& topo = precomputedTopo ? *precomputedTopo : (localTopo = BRepTopologyExtractor::extract(ws));
    const double effDeflection = detail::chooseEffectiveDeflectionMm(opts, topo);

    std::vector<OrthoRasterTri> tris;
    std::vector<OrthoRasterEdge> edges;
    std::vector<OrthoFaceMeta> facesMeta;
    std::vector<OrthoEntityMeta> entitiesMeta;
    Eigen::Vector3d bMin, bMax;
    buildSceneMeshAndEdges(ws, topo, effDeflection, tris, edges, facesMeta, entitiesMeta, bMin, bMax);

    Eigen::Vector3d roiMin = bMin, roiMax = bMax;
    rep.roiActive = detail::resolveRoiWorldBounds(opts, tris, edges, facesMeta, entitiesMeta, roiMin, roiMax);
    if (rep.roiActive) {
        rep.effectiveRoiMinMm = roiMin;
        rep.effectiveRoiMaxMm = roiMax;
    }

    std::vector<std::uint8_t> rgb(static_cast<std::size_t>(imgSize) * static_cast<std::size_t>(imgSize) * 3ULL);
    for (std::size_t i = 0; i < rgb.size(); i += 3) {
        rgb[i + 0] = 15U;
        rgb[i + 1] = 23U;
        rgb[i + 2] = 42U;
    }

    std::vector<float> zBuf(static_cast<std::size_t>(imgSize) * static_cast<std::size_t>(imgSize),
                            -std::numeric_limits<float>::infinity());
    std::vector<int> faceIdBuf(static_cast<std::size_t>(imgSize) * static_cast<std::size_t>(imgSize), -1);
    std::vector<int> entIdBuf(static_cast<std::size_t>(imgSize) * static_cast<std::size_t>(imgSize), -1);

    struct ViewTile { QString id; QString title; int x0; int y0; };
    const ViewTile tiles[4] = {
        {QStringLiteral("front"), QStringLiteral("FRONT"),     0,    0},
        {QStringLiteral("top"),   QStringLiteral("TOP"),       half, 0},
        {QStringLiteral("right"), QStringLiteral("RIGHT"),     0,    half},
        {QStringLiteral("iso"),   QStringLiteral("ISO-ORTHO"), half, half}
    };

    const bool hasGeom = !tris.empty() && bMin.allFinite() && bMax.allFinite();
    const Eigen::Vector3d viewBoxMin = rep.roiActive ? roiMin : bMin;
    const Eigen::Vector3d viewBoxMax = rep.roiActive ? roiMax : bMax;
    const Eigen::Vector3d center = hasGeom ? Eigen::Vector3d(0.5 * (viewBoxMin + viewBoxMax)) : Eigen::Vector3d::Zero();
    const double sceneDiag = hasGeom ? std::max(1.0, (bMax - bMin).norm()) : 100.0;
    const double viewDiag = hasGeom ? std::max(1.0, (viewBoxMax - viewBoxMin).norm()) : 100.0;
    const double biasDiag = std::min(sceneDiag, viewDiag);

    for (const ViewTile& tile : tiles) {
        const auto viewSpec = Model::ViewOrientationMath::findStandardView(tile.id);
        const Eigen::Vector3d wEye(viewSpec.eyeDirection.x(), viewSpec.eyeDirection.y(), viewSpec.eyeDirection.z());
        const Eigen::Vector3d vUp(viewSpec.viewUp.x(), viewSpec.viewUp.y(), viewSpec.viewUp.z());
        const Eigen::Vector3d uRight = vUp.cross(wEye).normalized();
        const Eigen::Vector3d orthoUp = wEye.cross(uRight).normalized();

        if (hasGeom) {
            double minU = 1e18, maxU = -1e18, minV = 1e18, maxV = -1e18;
            if (rep.roiActive) {
                for (int mask = 0; mask < 8; ++mask) {
                    const Eigen::Vector3d corner(
                        (mask & 1) ? viewBoxMax.x() : viewBoxMin.x(),
                        (mask & 2) ? viewBoxMax.y() : viewBoxMin.y(),
                        (mask & 4) ? viewBoxMax.z() : viewBoxMin.z());
                    const Eigen::Vector3d d = corner - center;
                    const double u = d.dot(uRight), v = d.dot(orthoUp);
                    minU = std::min(minU, u); maxU = std::max(maxU, u);
                    minV = std::min(minV, v); maxV = std::max(maxV, v);
                }
            } else {
                for (const auto& t : tris) {
                    for (const Eigen::Vector3d* pv : {&t.v0, &t.v1, &t.v2}) {
                        const Eigen::Vector3d d = *pv - center;
                        const double u = d.dot(uRight), v = d.dot(orthoUp);
                        minU = std::min(minU, u); maxU = std::max(maxU, u);
                        minV = std::min(minV, v); maxV = std::max(maxV, v);
                    }
                }
            }
            const double span = std::max({1e-3, maxU - minU, maxV - minV});
            const double midU = 0.5 * (minU + maxU);
            const double midV = 0.5 * (minV + maxV);
            const double scale = (static_cast<double>(half) * 0.72) / span;
            const double cxPx = tile.x0 + 0.5 * half;
            const double cyPx = tile.y0 + 0.5 * half;

            auto projectPt = [&](const Eigen::Vector3d& p) -> Eigen::Vector3d {
                const Eigen::Vector3d d = p - center;
                return {cxPx + (d.dot(uRight) - midU) * scale, cyPx - (d.dot(orthoUp) - midV) * scale, d.dot(wEye)};
            };

            const Eigen::Vector3d keyLight = (0.55 * wEye + 0.45 * orthoUp + 0.35 * uRight).normalized();
            for (const auto& tri : tris) {
                const Eigen::Vector3d p0 = projectPt(tri.v0);
                const Eigen::Vector3d p1 = projectPt(tri.v1);
                const Eigen::Vector3d p2 = projectPt(tri.v2);

                const int minX = std::max(tile.x0 + 1, static_cast<int>(std::floor(std::min({p0.x(), p1.x(), p2.x()}))));
                const int maxX = std::min(tile.x0 + half - 2, static_cast<int>(std::ceil(std::max({p0.x(), p1.x(), p2.x()}))));
                const int minY = std::max(tile.y0 + 1, static_cast<int>(std::floor(std::min({p0.y(), p1.y(), p2.y()}))));
                const int maxY = std::min(tile.y0 + half - 2, static_cast<int>(std::ceil(std::max({p0.y(), p1.y(), p2.y()}))));
                if (minX > maxX || minY > maxY) continue;

                const double area2 = (p1.x() - p0.x()) * (p2.y() - p0.y()) - (p1.y() - p0.y()) * (p2.x() - p0.x());
                if (std::abs(area2) <= 1e-6) continue;
                const double invArea2 = 1.0 / area2;

                const double ndotl = std::max(0.0, std::abs(tri.normal.dot(keyLight)));
                const double shade = 0.30 + 0.68 * ndotl;
                const double baseR = tri.isTube ? 245.0 : ((tri.entityIdx % 2 == 0) ? 96.0 : 129.0);
                const double baseG = tri.isTube ? 158.0 : ((tri.entityIdx % 2 == 0) ? 165.0 : 140.0);
                const double baseB = tri.isTube ? 11.0  : ((tri.entityIdx % 2 == 0) ? 250.0 : 248.0);
                const auto cr = static_cast<std::uint8_t>(std::clamp(baseR * shade, 0.0, 255.0));
                const auto cg = static_cast<std::uint8_t>(std::clamp(baseG * shade, 0.0, 255.0));
                const auto cb = static_cast<std::uint8_t>(std::clamp(baseB * shade, 0.0, 255.0));

                for (int py = minY; py <= maxY; ++py) {
                    const double y = py + 0.5;
                    for (int px = minX; px <= maxX; ++px) {
                        const double x = px + 0.5;
                        const double w0 = ((p1.x() - x) * (p2.y() - y) - (p1.y() - y) * (p2.x() - x)) * invArea2;
                        const double w1 = ((p2.x() - x) * (p0.y() - y) - (p2.y() - y) * (p0.x() - x)) * invArea2;
                        const double w2 = 1.0 - w0 - w1;
                        if (w0 < -1e-5 || w1 < -1e-5 || w2 < -1e-5) continue;

                        const float z = static_cast<float>(w0 * p0.z() + w1 * p1.z() + w2 * p2.z());
                        const std::size_t idx = static_cast<std::size_t>(py) * imgSize + px;
                        if (z > zBuf[idx]) {
                            zBuf[idx] = z;
                            faceIdBuf[idx] = tri.globalFaceIdx;
                            entIdBuf[idx] = tri.entityIdx;
                            rgb[idx * 3 + 0] = cr; rgb[idx * 3 + 1] = cg; rgb[idx * 3 + 2] = cb;
                        }
                    }
                }
            }

            const float adjBias = static_cast<float>(biasDiag * 3.5e-3);
            const float strictBias = static_cast<float>(biasDiag * 1.5e-4);
            std::map<QString, Eigen::Vector2i> visibleEdgeAnchor;
            std::map<QString, Eigen::Vector3d> edgeMidWorld;
            for (const auto& re : edges) {
                int visSamples = 0, totSamples = 0;
                Eigen::Vector2i midAnchor(0, 0);
                for (std::size_t s = 0; s + 1 < re.polyline.size(); ++s) {
                    const Eigen::Vector3d a = projectPt(re.polyline[s]);
                    const Eigen::Vector3d b = projectPt(re.polyline[s + 1]);
                    const int steps = std::min(2048, std::max(2, static_cast<int>(std::ceil(std::hypot(b.x() - a.x(), b.y() - a.y())))));
                    for (int k = 0; k <= steps; ++k) {
                        const double alpha = static_cast<double>(k) / steps;
                        const int px = static_cast<int>(std::floor(a.x() + alpha * (b.x() - a.x())));
                        const int py = static_cast<int>(std::floor(a.y() + alpha * (b.y() - a.y())));
                        const float pz = static_cast<float>(a.z() + alpha * (b.z() - a.z()));
                        if (px <= tile.x0 + 1 || px >= tile.x0 + half - 2 || py <= tile.y0 + 1 || py >= tile.y0 + half - 2) continue;
                        ++totSamples;
                        const std::size_t idx = static_cast<std::size_t>(py) * imgSize + px;
                        bool vis = (pz + strictBias >= zBuf[idx]);
                        if (!vis && (re.adjFace0 >= 0 || re.adjFace1 >= 0)) {
                            for (int dy = -1; dy <= 1 && !vis; ++dy) {
                                for (int dx = -1; dx <= 1; ++dx) {
                                    const std::size_t nIdx = static_cast<std::size_t>(py + dy) * imgSize + (px + dx);
                                    const int nf = faceIdBuf[nIdx];
                                    if ((nf == re.adjFace0 || nf == re.adjFace1) && (pz + adjBias >= zBuf[nIdx])) { vis = true; break; }
                                }
                            }
                        }
                        if (vis) {
                            ++visSamples;
                            if (s == re.polyline.size() / 2) midAnchor = {px, py};
                            else if (midAnchor.x() == 0 && midAnchor.y() == 0) midAnchor = {px, py};
                            rgb[idx * 3 + 0] = 226U; rgb[idx * 3 + 1] = 232U; rgb[idx * 3 + 2] = 240U;
                        }
                    }
                }
                if (!re.handle.isEmpty() && totSamples > 0 && visSamples * 3 >= totSamples) {
                    if (!rep.visibleEdgesByView[tile.id].contains(re.handle)) rep.visibleEdgesByView[tile.id].append(re.handle);
                    visibleEdgeAnchor[re.handle] = midAnchor;
                    if (!re.polyline.empty()) edgeMidWorld[re.handle] = re.polyline[re.polyline.size() / 2];
                }
            }

            detail::collectAndPlaceTileSomLabels(
                tile.id, tile.x0, tile.y0, half, imgSize, opts, rep.roiActive, viewBoxMin, viewBoxMax,
                faceIdBuf, entIdBuf, facesMeta, entitiesMeta, visibleEdgeAnchor, edgeMidWorld, rgb, rep);
        }
        detail::drawViewTitleRgb888(rgb, imgSize, imgSize, tile.x0 + 8, tile.y0 + 6,
                                    rep.roiActive ? QStringLiteral("%1 [ROI]").arg(tile.title) : tile.title);
    }

    for (int i = 0; i < imgSize; ++i) {
        const std::size_t vIdx = (static_cast<std::size_t>(i) * imgSize + half) * 3ULL;
        const std::size_t hIdx = (static_cast<std::size_t>(half) * imgSize + i) * 3ULL;
        rgb[vIdx + 0] = rgb[hIdx + 0] = 51U;
        rgb[vIdx + 1] = rgb[hIdx + 1] = 65U;
        rgb[vIdx + 2] = rgb[hIdx + 2] = 85U;
    }

    rep.pngBytes = detail::encodeRgb888ToPng(imgSize, imgSize, rgb);
    if (rep.pngBytes.isEmpty()) {
        rep.errorMessage = QStringLiteral("Failed to encode PNG quad sheet.");
        return rep;
    }
    if (!outputPngPath.trimmed().isEmpty()) {
        QFileInfo(outputPngPath).dir().mkpath(QStringLiteral("."));
        QSaveFile f(outputPngPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
            f.write(rep.pngBytes) != rep.pngBytes.size() || !f.commit()) {
            rep.errorMessage = QStringLiteral("Failed to write PNG to '%1'.").arg(outputPngPath);
            return rep;
        }
        rep.outputPath = outputPngPath;
    }
    rep.success = true;
    rep.renderTimeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return rep;
}

} // namespace TubeCAD::Workspace
