// libs/TubeCAD.Workspace/src/ScanAnalyticQueryEngine.cpp
// Layer 2 On-Demand Point2CAD Analytic Scan Query Engine (< 5 ms on ImmutableRawMesh + ScanBvh, ZERO VTK/QtGui).
#include <TubeCAD/Workspace/ScanAnalyticQueryEngine.h>

#include <TubeCAD/Scan/LiveSectionSlicer.h>
#include <TubeCAD/Scan/ScanPrimitiveFitter.h>
#include <TubeCAD/Scan/ScanRegionGrowing.h>

#include <chrono>
#include <cmath>

namespace TubeCAD::Workspace {

namespace {

QJsonArray vec3ToJson(const Eigen::Vector3d& v)
{
    return QJsonArray{v.x(), v.y(), v.z()};
}

bool jsonToVec3(const QJsonValue& val, Eigen::Vector3d& out)
{
    if (val.isArray()) {
        const QJsonArray a = val.toArray();
        if (a.size() != 3 || !a[0].isDouble() || !a[1].isDouble() || !a[2].isDouble()) return false;
        out = Eigen::Vector3d(a[0].toDouble(), a[1].toDouble(), a[2].toDouble());
        return out.allFinite();
    }
    if (val.isObject()) {
        const QJsonObject o = val.toObject();
        out = Eigen::Vector3d(o.value(QStringLiteral("x")).toDouble(),
                              o.value(QStringLiteral("y")).toDouble(),
                              o.value(QStringLiteral("z")).toDouble());
        return out.allFinite();
    }
    return false;
}

QString kindToString(ScanQueryKind k)
{
    switch (k) {
        case ScanQueryKind::FitPlane:    return QStringLiteral("scan.fit_plane");
        case ScanQueryKind::FitCylinder: return QStringLiteral("scan.fit_cylinder");
        case ScanQueryKind::ExtractStud: return QStringLiteral("scan.extract_stud");
        case ScanQueryKind::Raycast:     return QStringLiteral("scan.raycast");
        case ScanQueryKind::LiveSection: return QStringLiteral("scan.live_section");
    }
    return QStringLiteral("scan.fit_plane");
}

bool kindFromString(const QString& s, ScanQueryKind& out)
{
    const QString t = s.trimmed().toLower();
    if (t == QLatin1String("scan.fit_plane") || t == QLatin1String("fit_plane"))       { out = ScanQueryKind::FitPlane; return true; }
    if (t == QLatin1String("scan.fit_cylinder") || t == QLatin1String("fit_cylinder")) { out = ScanQueryKind::FitCylinder; return true; }
    if (t == QLatin1String("scan.extract_stud") || t == QLatin1String("extract_stud")) { out = ScanQueryKind::ExtractStud; return true; }
    if (t == QLatin1String("scan.raycast") || t == QLatin1String("raycast"))           { out = ScanQueryKind::Raycast; return true; }
    if (t == QLatin1String("scan.live_section") || t == QLatin1String("live_section")) { out = ScanQueryKind::LiveSection; return true; }
    return false;
}

QString suggestMetricThreadFromDiaMm(double diaMm)
{
    struct Entry { double nominalMm; const char* name; };
    static constexpr Entry kTable[] = {
        {5.0, "M5"}, {6.0, "M6"}, {8.0, "M8"}, {10.0, "M10"},
        {12.0, "M12"}, {14.0, "M14"}, {16.0, "M16"}, {20.0, "M20"}
    };
    const char* best = "";
    double bestDiff = 1e9;
    for (const auto& e : kTable) {
        const double d = std::abs(diaMm - e.nominalMm);
        if (d < bestDiff) { bestDiff = d; best = e.name; }
    }
    return (bestDiff <= 1.25) ? QString::fromLatin1(best) : QString();
}

void simplifyRdp2D(const std::vector<Eigen::Vector2d>& pts,
                   double eps,
                   int first,
                   int last,
                   std::vector<uint8_t>& keep)
{
    if (last <= first + 1) return;
    const Eigen::Vector2d a = pts[static_cast<size_t>(first)];
    const Eigen::Vector2d b = pts[static_cast<size_t>(last)];
    const Eigen::Vector2d ab = b - a;
    const double lenSq = ab.squaredNorm();

    double maxDist = -1.0;
    int bestIdx = -1;
    for (int i = first + 1; i < last; ++i) {
        double d = 0.0;
        if (lenSq <= 1e-18) {
            d = (pts[static_cast<size_t>(i)] - a).norm();
        } else {
            const double t = std::clamp((pts[static_cast<size_t>(i)] - a).dot(ab) / lenSq, 0.0, 1.0);
            d = (pts[static_cast<size_t>(i)] - (a + t * ab)).norm();
        }
        if (d > maxDist) { maxDist = d; bestIdx = i; }
    }
    if (maxDist > eps && bestIdx > first) {
        keep[static_cast<size_t>(bestIdx)] = 1U;
        simplifyRdp2D(pts, eps, first, bestIdx, keep);
        simplifyRdp2D(pts, eps, bestIdx, last, keep);
    }
}

} // namespace

QJsonObject ScanQueryRequest::toJson() const
{
    QJsonObject o{
        {QStringLiteral("queryType"), kindToString(kind)},
        {QStringLiteral("seedPointWorld"), vec3ToJson(seedPointWorld)},
        {QStringLiteral("directionWorld"), vec3ToJson(directionWorld)},
        {QStringLiteral("radiusMm"), radiusMm},
        {QStringLiteral("rdpTolMm"), rdpTolMm}
    };
    if (!explicitPointsWorld.empty()) {
        QJsonArray pts;
        for (const auto& p : explicitPointsWorld) pts.append(vec3ToJson(p));
        o[QStringLiteral("pointsWorld")] = pts;
    }
    return o;
}

bool ScanQueryRequest::fromJson(const QJsonObject& obj, ScanQueryRequest& out, QString* errorOut)
{
    out = ScanQueryRequest{};
    const QString qt = obj.contains(QStringLiteral("queryType"))
        ? obj.value(QStringLiteral("queryType")).toString()
        : (obj.contains(QStringLiteral("query"))
               ? obj.value(QStringLiteral("query")).toString()
               : obj.value(QStringLiteral("type")).toString());
    if (!kindFromString(qt, out.kind)) {
        if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_SCAN_QUERY: '%1'").arg(qt);
        return false;
    }
    if (obj.contains(QStringLiteral("seedPointWorld"))) jsonToVec3(obj.value(QStringLiteral("seedPointWorld")), out.seedPointWorld);
    else if (obj.contains(QStringLiteral("originWorld"))) jsonToVec3(obj.value(QStringLiteral("originWorld")), out.seedPointWorld);
    else if (obj.contains(QStringLiteral("clickPointWorld"))) jsonToVec3(obj.value(QStringLiteral("clickPointWorld")), out.seedPointWorld);
    else if (obj.contains(QStringLiteral("planeOriginWorld"))) jsonToVec3(obj.value(QStringLiteral("planeOriginWorld")), out.seedPointWorld);

    if (obj.contains(QStringLiteral("directionWorld"))) jsonToVec3(obj.value(QStringLiteral("directionWorld")), out.directionWorld);
    else if (obj.contains(QStringLiteral("planeNormalWorld"))) jsonToVec3(obj.value(QStringLiteral("planeNormalWorld")), out.directionWorld);

    if (obj.contains(QStringLiteral("radiusMm"))) out.radiusMm = obj.value(QStringLiteral("radiusMm")).toDouble(25.0);
    else if (obj.contains(QStringLiteral("searchRadiusMm"))) out.radiusMm = obj.value(QStringLiteral("searchRadiusMm")).toDouble(25.0);
    if (obj.contains(QStringLiteral("rdpTolMm"))) out.rdpTolMm = obj.value(QStringLiteral("rdpTolMm")).toDouble(0.10);

    if (obj.value(QStringLiteral("pointsWorld")).isArray()) {
        for (const QJsonValue& pv : obj.value(QStringLiteral("pointsWorld")).toArray()) {
            Eigen::Vector3d p;
            if (jsonToVec3(pv, p)) out.explicitPointsWorld.push_back(p);
        }
    }
    return true;
}

QJsonObject ScanQueryResult::toJson() const
{
    QJsonObject o{
        {QStringLiteral("valid"), valid},
        {QStringLiteral("queryType"), queryType},
        {QStringLiteral("elapsedMs"), elapsedMs},
        {QStringLiteral("originOrPointMm"), vec3ToJson(originOrPointMm)},
        {QStringLiteral("normalOrAxis"), vec3ToJson(normalOrAxis)}
    };
    if (!errorCode.isEmpty()) o[QStringLiteral("errorCode")] = errorCode;
    if (!warningCode.isEmpty()) o[QStringLiteral("warningCode")] = warningCode;
    if (radiusMm > 0.0) o[QStringLiteral("radiusMm")] = radiusMm;
    if (nominalDiaMm > 0.0) o[QStringLiteral("nominalDiaMm")] = nominalDiaMm;
    if (lengthMm > 0.0) o[QStringLiteral("lengthMm")] = lengthMm;
    if (rmsErrorMm > 0.0 || valid) o[QStringLiteral("rmsErrorMm")] = rmsErrorMm;
    if (arcCoverageDeg > 0.0) o[QStringLiteral("arcCoverageDeg")] = arcCoverageDeg;
    if (inlierCount > 0) {
        o[QStringLiteral("inlierCount")] = inlierCount;
        o[QStringLiteral("inlierRatio")] = inlierRatio;
    }
    if (!suggestedThread.isEmpty()) o[QStringLiteral("suggestedThread")] = suggestedThread;
    if (queryType == QLatin1String("scan.raycast")) {
        o[QStringLiteral("hit")] = hit;
        o[QStringLiteral("distanceMm")] = distanceMm;
        o[QStringLiteral("triangleIndex")] = triangleIndex;
    }
    if (queryType == QLatin1String("scan.live_section")) {
        o[QStringLiteral("polylineCount")] = polylineCount;
        o[QStringLiteral("rawSegmentCount")] = rawSegmentCount;
        o[QStringLiteral("polylines2D")] = polylinesJson;
    }
    return o;
}

ScanQueryResult ScanAnalyticQueryEngine::execute(const CadWorkspaceDocument& ws, const ScanQueryRequest& req)
{
    const auto t0 = std::chrono::steady_clock::now();
    ScanQueryResult out;
    out.queryType = kindToString(req.kind);

    const auto rawMesh = ws.rawScanMesh();
    const auto bvh = ws.scanBvh();
    if (!rawMesh || rawMesh->empty() || !bvh || bvh->empty()) {
        out.errorCode = QStringLiteral("ERR_NO_SCAN_LOADED");
        return out;
    }

    const Scan::ScanTransform& xform = ws.scanState().transform;
    const double scale = (xform.isValid() && xform.scale > 1e-9) ? xform.scale : 1.0;

    Scan::QueryFilter filter;
    const Scan::BoundingBox3f* cropPtr = nullptr;
    if (ws.scanState().cropActive && ws.scanState().cropBox.valid) {
        cropPtr = &ws.scanState().cropBox;
        filter.cropBox = cropPtr;
    }
    if (!ws.scanState().hiddenTriangleFlags.empty()) {
        filter.hiddenFlags = &ws.scanState().hiddenTriangleFlags;
    }
    const Scan::QueryFilter* filterPtr = (filter.cropBox || filter.hiddenFlags) ? &filter : nullptr;

    switch (req.kind) {
        case ScanQueryKind::FitPlane: {
            std::vector<Eigen::Vector3d> ptsWorld = req.explicitPointsWorld;
            if (ptsWorld.empty()) {
                const Eigen::Vector3d rawCenter = xform.worldToRaw(req.seedPointWorld);
                std::vector<uint32_t> tris;
                bvh->queryRadius(rawCenter, std::max(0.5, req.radiusMm) / scale, tris, filterPtr);
                std::vector<Eigen::Vector3d> rawPts;
                Scan::collectUniqueVerticesFromTriangles(*rawMesh, tris, rawPts, nullptr);
                ptsWorld.reserve(rawPts.size());
                for (const auto& rp : rawPts) ptsWorld.push_back(xform.rawToWorld(rp));
            }
            const auto pr = Scan::fitPlaneIrls(ptsWorld);
            out.valid = pr.valid;
            out.errorCode = QString::fromStdString(pr.errorCode);
            out.originOrPointMm = pr.origin;
            out.normalOrAxis = pr.normal;
            out.uAxis = pr.uAxis;
            out.vAxis = pr.vAxis;
            out.rmsErrorMm = pr.rmsErrorMm;
            out.maxErrorMm = pr.maxErrorMm;
            out.inlierRatio = pr.inlierRatio;
            out.inlierCount = static_cast<int>(pr.inlierCount);
            break;
        }
        case ScanQueryKind::FitCylinder: {
            const Eigen::Vector3d rawCenter = xform.worldToRaw(req.seedPointWorld);
            std::vector<uint32_t> tris;
            bvh->queryRadius(rawCenter, std::max(1.0, req.radiusMm) / scale, tris, filterPtr);
            std::vector<Eigen::Vector3d> rawPts, rawNorms;
            Scan::collectUniqueVerticesFromTriangles(*rawMesh, tris, rawPts, &rawNorms);
            std::vector<Eigen::Vector3d> wPts(rawPts.size()), wNorms(rawNorms.size());
            for (std::size_t i = 0; i < rawPts.size(); ++i) {
                wPts[i] = xform.rawToWorld(rawPts[i]);
                wNorms[i] = xform.rawNormalToWorld(rawNorms[i]);
            }
            const auto cr = Scan::fitCylinderRansacLm(wPts, wNorms);
            out.valid = cr.valid;
            out.errorCode = QString::fromStdString(cr.errorCode);
            out.warningCode = QString::fromStdString(cr.warningCode);
            out.originOrPointMm = cr.axisOrigin;
            out.normalOrAxis = cr.axisDirection;
            out.radiusMm = cr.radiusMm;
            out.nominalDiaMm = 2.0 * cr.radiusMm;
            if (cr.valid) out.suggestedThread = suggestMetricThreadFromDiaMm(out.nominalDiaMm);
            out.lengthMm = cr.lengthMm;
            out.rmsErrorMm = cr.rmsErrorMm;
            out.arcCoverageDeg = cr.arcCoverageDeg;
            out.inlierRatio = cr.inlierRatio;
            out.inlierCount = static_cast<int>(cr.inlierCount);
            break;
        }
        case ScanQueryKind::ExtractStud: {
            Scan::StudBoltOptions sopts;
            sopts.searchRadiusMm = std::max(5.0, req.radiusMm) / scale;
            sopts.minShaftRadiusMm = 1.5 / scale;
            sopts.maxShaftRadiusMm = 20.0 / scale;
            sopts.shaftDistanceTolMm = 0.8 / scale;
            sopts.fallbackShaftDistanceTolMm = 1.5 / scale;
            sopts.shaftRefineMarginMm = 2.0 / scale;
            sopts.baseRadialClearanceMm = 0.5 / scale;
            sopts.baseMinSigmaMm = 0.02 / scale;
            sopts.filter = filterPtr;
            const Eigen::Vector3d rawClick = xform.worldToRaw(req.seedPointWorld);
            const auto sr = Scan::extractStudBolt(*rawMesh, *bvh, rawClick, sopts);
            out.valid = sr.valid;
            out.errorCode = QString::fromStdString(sr.errorCode);
            if (sr.valid) {
                out.originOrPointMm = xform.rawToWorld(sr.basePoint);
                out.normalOrAxis = xform.rawNormalToWorld(sr.axisDirection);
                out.radiusMm = sr.shaftRadiusMm * scale;
                out.nominalDiaMm = 2.0 * out.radiusMm;
                out.suggestedThread = (std::abs(scale - 1.0) > 1e-6)
                    ? suggestMetricThreadFromDiaMm(out.nominalDiaMm)
                    : QString::fromStdString(sr.suggestedThread);
                out.rmsErrorMm = sr.shaftRmsMm * scale;
                out.inlierCount = static_cast<int>(sr.shaftInliers + sr.baseInliers);
            }
            break;
        }
        case ScanQueryKind::Raycast: {
            Eigen::Vector3d rawO, rawD;
            if (!xform.worldRayToRaw(req.seedPointWorld, req.directionWorld, rawO, rawD)) {
                out.errorCode = QStringLiteral("ERR_INVALID_RAY");
                break;
            }
            Scan::RayHit hit;
            if (bvh->raycast(rawO, rawD, hit, filterPtr)) {
                out.valid = true;
                out.hit = true;
                out.originOrPointMm = xform.rawToWorld(hit.position);
                out.normalOrAxis = xform.rawNormalToWorld(hit.normal);
                out.distanceMm = (out.originOrPointMm - req.seedPointWorld).norm();
                out.triangleIndex = static_cast<int>(hit.triangleIndex);
            } else {
                out.valid = true;
                out.hit = false;
            }
            break;
        }
        case ScanQueryKind::LiveSection: {
            const Eigen::Vector3d rawOrigin = xform.worldToRaw(req.seedPointWorld);
            Eigen::Vector3d rawNormal = req.directionWorld;
            if (xform.isValid()) {
                rawNormal = (xform.alignmentMatrix.block<3, 3>(0, 0).transpose() * req.directionWorld);
            }
            if (rawNormal.norm() <= 1e-12) {
                out.errorCode = QStringLiteral("ERR_INVALID_PLANE_NORMAL");
                break;
            }
            rawNormal.normalize();
            const auto sec = Scan::sliceMeshWithPlane(*rawMesh, *bvh, rawOrigin, rawNormal, filterPtr);
            out.valid = sec.valid;
            out.originOrPointMm = req.seedPointWorld;
            out.normalOrAxis = req.directionWorld.normalized();
            out.uAxis = xform.rawNormalToWorld(sec.uAxis);
            out.vAxis = xform.rawNormalToWorld(sec.vAxis);
            out.polylineCount = static_cast<int>(sec.polylines.size());
            out.rawSegmentCount = static_cast<int>(sec.rawSegmentCount);

            const double rdpTolRaw = std::max(0.0, req.rdpTolMm / scale);
            for (const auto& pl : sec.polylines) {
                QJsonArray ptsArr;
                if (rdpTolRaw > 1e-6 && pl.points2D.size() > 3) {
                    std::vector<uint8_t> keep(pl.points2D.size(), 0U);
                    keep.front() = 1U;
                    keep.back() = 1U;
                    simplifyRdp2D(pl.points2D, rdpTolRaw, 0, static_cast<int>(pl.points2D.size() - 1), keep);
                    for (std::size_t i = 0; i < pl.points2D.size(); ++i) {
                        if (keep[i]) {
                            ptsArr.append(QJsonArray{pl.points2D[i].x() * scale, pl.points2D[i].y() * scale});
                        }
                    }
                } else {
                    for (const auto& p2 : pl.points2D) {
                        ptsArr.append(QJsonArray{p2.x() * scale, p2.y() * scale});
                    }
                }
                out.polylinesJson.append(QJsonObject{
                    {QStringLiteral("closed"), pl.closed},
                    {QStringLiteral("points"), ptsArr}
                });
            }
            break;
        }
    }

    out.elapsedMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return out;
}

ScanQueryResult ScanAnalyticQueryEngine::executeJson(const CadWorkspaceDocument& ws, const QJsonObject& reqJson)
{
    ScanQueryRequest req;
    QString err;
    if (!ScanQueryRequest::fromJson(reqJson, req, &err)) {
        ScanQueryResult bad;
        bad.valid = false;
        bad.errorCode = err;
        return bad;
    }
    return execute(ws, req);
}

} // namespace TubeCAD::Workspace
