// libs/TubeCAD.Workspace/src/WorkspaceScanDomainOps.cpp
// Layer 2 reversible ScanPrep + Datum + LiveSection domain ops & compressed hiddenMaskZ snapshot (ZERO VTK/QtGui).
#include "WorkspaceDomainOps.h"

#include <TubeCAD/Scan/ScanAlignment.h>
#include <TubeCAD/Scan/ScanPrepOps.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QCryptographicHash>
#include <QJsonArray>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace TubeCAD::Workspace::detail {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr qsizetype kMaxHiddenMaskTriangles = 32 * 1024 * 1024;
constexpr qsizetype kMaxHiddenMaskBase64Chars = 48 * 1024 * 1024;

QJsonArray vec3Json(const Eigen::Vector3d& v)
{
    return QJsonArray{v.x(), v.y(), v.z()};
}

Eigen::Vector3d jsonToVec3(const QJsonValue& val, const Eigen::Vector3d& fb = Eigen::Vector3d::Zero())
{
    if (!val.isArray()) return fb;
    const QJsonArray a = val.toArray();
    if (a.size() != 3) return fb;
    return Eigen::Vector3d(a[0].toDouble(), a[1].toDouble(), a[2].toDouble());
}

QJsonArray mat4Json(const Eigen::Matrix4d& m)
{
    QJsonArray rows;
    for (int r = 0; r < 4; ++r) {
        rows.append(QJsonArray{m(r, 0), m(r, 1), m(r, 2), m(r, 3)});
    }
    return rows;
}

Eigen::Matrix4d jsonToMat4(const QJsonArray& rows)
{
    Eigen::Matrix4d m = Eigen::Matrix4d::Identity();
    if (rows.size() != 4) return m;
    for (int r = 0; r < 4; ++r) {
        const QJsonArray col = rows[r].toArray();
        if (col.size() == 4) {
            for (int c = 0; c < 4; ++c) m(r, c) = col[c].toDouble();
        }
    }
    return m;
}

std::uint64_t fnv1aHiddenFlags(const std::vector<std::uint8_t>& flags) noexcept
{
    std::uint64_t h = 14695981039346656037ULL;
    for (std::uint8_t b : flags) {
        h ^= static_cast<std::uint64_t>(b != 0 ? 1U : 0U);
        h *= 1099511628211ULL;
    }
    return h;
}

} // namespace

QJsonObject captureScanDomainState(const CadWorkspaceDocument& ws)
{
    const auto& ss = ws.scanState();
    QJsonObject o{
        {QStringLiteral("scanHasState"), ss.hasState},
        {QStringLiteral("scanScale"), ss.transform.scale},
        {QStringLiteral("scanAlign"), mat4Json(ss.transform.alignmentMatrix)},
        {QStringLiteral("cropActive"), ss.cropActive},
        {QStringLiteral("cropValid"), ss.cropBox.valid},
        {QStringLiteral("cropMin"), QJsonArray{ss.cropBox.min[0], ss.cropBox.min[1], ss.cropBox.min[2]}},
        {QStringLiteral("cropMax"), QJsonArray{ss.cropBox.max[0], ss.cropBox.max[1], ss.cropBox.max[2]}},
        {QStringLiteral("hiddenIslandCount"), static_cast<qint64>(ss.hiddenIslandCount)},
        {QStringLiteral("hiddenTriangleCount"), static_cast<qint64>(ss.hiddenTriangleCount)},
        {QStringLiteral("liveSectionActive"), ss.liveSectionActive},
        {QStringLiteral("liveSectionAutoClip"), ss.liveSectionAutoClip},
        {QStringLiteral("liveSectionOrigin"), vec3Json(ss.liveSectionOrigin)},
        {QStringLiteral("liveSectionNormal"), vec3Json(ss.liveSectionNormal)}
    };

    if (!ss.hiddenTriangleFlags.empty() &&
        ss.hiddenTriangleFlags.size() <= static_cast<std::size_t>(kMaxHiddenMaskTriangles)) {
        QByteArray raw(static_cast<qsizetype>(ss.hiddenTriangleFlags.size()), '\0');
        for (std::size_t i = 0; i < ss.hiddenTriangleFlags.size(); ++i) {
            raw[static_cast<qsizetype>(i)] = (ss.hiddenTriangleFlags[i] != 0) ? '\x01' : '\x00';
        }
        const QByteArray comp = qCompress(raw, 6);
        const QByteArray b64 = comp.toBase64();
        if (!comp.isEmpty() && b64.size() <= kMaxHiddenMaskBase64Chars) {
            o[QStringLiteral("hiddenMaskLen")] = static_cast<qint64>(ss.hiddenTriangleFlags.size());
            o[QStringLiteral("hiddenMaskZ")] = QString::fromLatin1(b64);
        }
    }

    QJsonArray pts, axes, customPlanes;
    for (const auto& pt : ss.datumPoints) {
        pts.append(QJsonObject{
            {QStringLiteral("name"), pt.name},
            {QStringLiteral("position"), vec3Json(pt.position)},
            {QStringLiteral("visible"), pt.visible}
        });
    }
    for (const auto& ax : ss.datumAxes) {
        axes.append(QJsonObject{
            {QStringLiteral("name"), ax.name},
            {QStringLiteral("p1"), vec3Json(ax.p1)},
            {QStringLiteral("p2"), vec3Json(ax.p2)},
            {QStringLiteral("visible"), ax.visible}
        });
    }
    for (const auto& rp : ws.partDocument().referencePlanes()) {
        if (rp.isDefault) continue;
        const auto& org = rp.plane.origin();
        const auto& nrm = rp.plane.normal();
        const auto& xAx = rp.plane.xAxis();
        customPlanes.append(QJsonObject{
            {QStringLiteral("id"), rp.id},
            {QStringLiteral("name"), rp.name},
            {QStringLiteral("visible"), rp.isVisible},
            {QStringLiteral("origin"), QJsonArray{org.x(), org.y(), org.z()}},
            {QStringLiteral("normal"), QJsonArray{nrm.x(), nrm.y(), nrm.z()}},
            {QStringLiteral("xAxis"), QJsonArray{xAx.x(), xAx.y(), xAx.z()}}
        });
    }
    o[QStringLiteral("datumPoints")] = pts;
    o[QStringLiteral("datumAxes")] = axes;
    o[QStringLiteral("customRefPlanes")] = customPlanes;
    return o;
}

bool restoreScanDomainState(CadWorkspaceDocument& ws, const QJsonObject& snap, QString* errorOut)
{
    auto& ss = ws.scanState();
    ss = Model::ProjectScanStateV2{};
    ss.hasState = snap.value(QStringLiteral("scanHasState")).toBool(false);
    ss.transform.scale = snap.value(QStringLiteral("scanScale")).toDouble(1.0);
    ss.transform.alignmentMatrix = jsonToMat4(snap.value(QStringLiteral("scanAlign")).toArray());
    ss.cropActive = snap.value(QStringLiteral("cropActive")).toBool(false);
    ss.cropBox.valid = snap.value(QStringLiteral("cropValid")).toBool(false);
    const QJsonArray cMin = snap.value(QStringLiteral("cropMin")).toArray();
    const QJsonArray cMax = snap.value(QStringLiteral("cropMax")).toArray();
    if (cMin.size() == 3 && cMax.size() == 3) {
        for (int k = 0; k < 3; ++k) {
            ss.cropBox.min[k] = static_cast<float>(cMin[k].toDouble());
            ss.cropBox.max[k] = static_cast<float>(cMax[k].toDouble());
        }
    }
    ss.hiddenIslandCount = static_cast<std::uint64_t>(std::max<qint64>(0, snap.value(QStringLiteral("hiddenIslandCount")).toInteger(0)));
    ss.hiddenTriangleCount = static_cast<std::uint64_t>(std::max<qint64>(0, snap.value(QStringLiteral("hiddenTriangleCount")).toInteger(0)));

    if (snap.contains(QStringLiteral("hiddenMaskZ"))) {
        const auto maskLen = static_cast<std::uint64_t>(std::max<qint64>(0, snap.value(QStringLiteral("hiddenMaskLen")).toInteger(0)));
        const QByteArray comp = QByteArray::fromBase64(snap.value(QStringLiteral("hiddenMaskZ")).toString().toLatin1());
        if (maskLen == 0ULL || maskLen > static_cast<std::uint64_t>(kMaxHiddenMaskTriangles) || comp.size() < 6) {
            if (errorOut) *errorOut = QStringLiteral("Invalid compressed hiddenMaskZ in domain snapshot.");
            return false;
        }
        const std::uint32_t expectedLen =
            (static_cast<std::uint32_t>(static_cast<std::uint8_t>(comp[0])) << 24U) |
            (static_cast<std::uint32_t>(static_cast<std::uint8_t>(comp[1])) << 16U) |
            (static_cast<std::uint32_t>(static_cast<std::uint8_t>(comp[2])) << 8U) |
            static_cast<std::uint32_t>(static_cast<std::uint8_t>(comp[3]));
        if (expectedLen != static_cast<std::uint32_t>(maskLen)) {
            if (errorOut) *errorOut = QStringLiteral("hiddenMaskZ header length mismatch.");
            return false;
        }
        const QByteArray raw = qUncompress(comp);
        if (static_cast<std::uint64_t>(raw.size()) != maskLen) {
            if (errorOut) *errorOut = QStringLiteral("Failed to decompress hiddenMaskZ.");
            return false;
        }
        ss.hiddenTriangleFlags.resize(static_cast<std::size_t>(maskLen));
        for (qsizetype i = 0; i < raw.size(); ++i) {
            ss.hiddenTriangleFlags[static_cast<std::size_t>(i)] = (raw[i] != '\0') ? 1U : 0U;
        }
    }

    ss.liveSectionActive = snap.value(QStringLiteral("liveSectionActive")).toBool(false);
    ss.liveSectionAutoClip = snap.value(QStringLiteral("liveSectionAutoClip")).toBool(false);
    ss.liveSectionOrigin = jsonToVec3(snap.value(QStringLiteral("liveSectionOrigin")));
    const Eigen::Vector3d lsN = jsonToVec3(snap.value(QStringLiteral("liveSectionNormal")), Eigen::Vector3d::UnitZ());
    ss.liveSectionNormal = (lsN.norm() > 1e-9) ? Eigen::Vector3d(lsN.normalized()) : Eigen::Vector3d::UnitZ();

    for (const QJsonValue& pv : snap.value(QStringLiteral("datumPoints")).toArray()) {
        const QJsonObject po = pv.toObject();
        ss.datumPoints.push_back({
            po.value(QStringLiteral("name")).toString(QStringLiteral("DatumPoint")),
            jsonToVec3(po.value(QStringLiteral("position"))),
            po.value(QStringLiteral("visible")).toBool(true)
        });
    }
    for (const QJsonValue& av : snap.value(QStringLiteral("datumAxes")).toArray()) {
        const QJsonObject ao = av.toObject();
        ss.datumAxes.push_back({
            ao.value(QStringLiteral("name")).toString(QStringLiteral("DatumAxis")),
            jsonToVec3(ao.value(QStringLiteral("p1"))),
            jsonToVec3(ao.value(QStringLiteral("p2")), Eigen::Vector3d(0, 0, 50)),
            ao.value(QStringLiteral("visible")).toBool(true)
        });
    }

    if (snap.contains(QStringLiteral("customRefPlanes"))) {
        std::vector<int> existingIds;
        for (const auto& rp : ws.partDocument().referencePlanes()) {
            if (!rp.isDefault) existingIds.push_back(rp.id);
        }
        for (int pid : existingIds) ws.partDocument().removeReferencePlane(pid);
        for (const QJsonValue& rpv : snap.value(QStringLiteral("customRefPlanes")).toArray()) {
            const QJsonObject rpo = rpv.toObject();
            const Eigen::Vector3d org = jsonToVec3(rpo.value(QStringLiteral("origin")));
            const Eigen::Vector3d nrm = jsonToVec3(rpo.value(QStringLiteral("normal")), Eigen::Vector3d::UnitZ());
            const Eigen::Vector3d xAx = jsonToVec3(rpo.value(QStringLiteral("xAxis")), Eigen::Vector3d::UnitX());
            Geometry::Plane pln(Geometry::Point3(org.x(), org.y(), org.z()),
                                Geometry::Vector3(nrm.x(), nrm.y(), nrm.z()),
                                Geometry::Vector3(xAx.x(), xAx.y(), xAx.z()));
            ws.partDocument().addReferencePlaneWithId(
                rpo.value(QStringLiteral("id")).toInt(1),
                rpo.value(QStringLiteral("name")).toString(QStringLiteral("DatumPlane")),
                pln,
                rpo.value(QStringLiteral("visible")).toBool(true));
        }
    }

    if (ws.rawScanMesh() && ws.scanBvh()) {
        ws.setRawScanResources(ws.rawScanMesh(), ws.scanBvh());
    }
    return true;
}

void appendScanDomainDigest(QCryptographicHash& sha, const CadWorkspaceDocument& ws)
{
    auto addCanon = [&](double val, int prec = 3) {
        const double c = (!std::isfinite(val) || std::abs(val) < 1e-6) ? 0.0 : val;
        sha.addData(QByteArray::number(c, 'f', prec));
    };
    auto addVec3 = [&](const Eigen::Vector3d& v) {
        addCanon(v.x(), 3); sha.addData(",");
        addCanon(v.y(), 3); sha.addData(",");
        addCanon(v.z(), 3);
    };

    const auto& ss = ws.scanState();
    sha.addData("|scan:");
    sha.addData(ss.hasState ? "1:" : "0:");
    addCanon(ss.transform.scale, 6);
    if (ss.hasState) {
        sha.addData("|M4:");
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                addCanon(ss.transform.alignmentMatrix(r, c), 5);
                sha.addData(",");
            }
        }
        sha.addData(ss.cropActive ? ":C:" : ":NC");
        if (ss.cropActive && ss.cropBox.valid) {
            for (int k = 0; k < 3; ++k) { addCanon(ss.cropBox.min[k], 3); sha.addData(","); }
            for (int k = 0; k < 3; ++k) { addCanon(ss.cropBox.max[k], 3); sha.addData(","); }
        }
    } else {
        sha.addData(":NC");
    }

    if (!ss.hiddenTriangleFlags.empty() || ss.hiddenTriangleCount > 0 || ss.hiddenIslandCount > 0) {
        sha.addData("|isl:");
        sha.addData(QByteArray::number(static_cast<qulonglong>(ss.hiddenIslandCount)));
        sha.addData(":");
        sha.addData(QByteArray::number(static_cast<qulonglong>(ss.hiddenTriangleCount)));
        sha.addData(":");
        sha.addData(QByteArray::number(static_cast<qulonglong>(fnv1aHiddenFlags(ss.hiddenTriangleFlags)), 16));
    }
    if (ss.liveSectionActive) {
        sha.addData("|ls:");
        sha.addData(ss.liveSectionAutoClip ? "1:" : "0:");
        addVec3(ss.liveSectionOrigin);
        sha.addData(":");
        addVec3(ss.liveSectionNormal);
    }
    if (!ss.datumPoints.empty()) {
        sha.addData("|dp:");
        sha.addData(QByteArray::number(static_cast<int>(ss.datumPoints.size())));
        for (const auto& dp : ss.datumPoints) {
            sha.addData("|");
            sha.addData(dp.name.toUtf8());
            sha.addData(dp.visible ? ":1:" : ":0:");
            addVec3(dp.position);
        }
    }
    if (!ss.datumAxes.empty()) {
        sha.addData("|da:");
        sha.addData(QByteArray::number(static_cast<int>(ss.datumAxes.size())));
        for (const auto& da : ss.datumAxes) {
            sha.addData("|");
            sha.addData(da.name.toUtf8());
            sha.addData(da.visible ? ":1:" : ":0:");
            addVec3(da.p1);
            sha.addData("->");
            addVec3(da.p2);
        }
    }
    for (const auto& rp : ws.partDocument().referencePlanes()) {
        if (rp.isDefault) continue;
        sha.addData("|rp:");
        sha.addData(QByteArray::number(rp.id));
        sha.addData(":");
        sha.addData(rp.name.toUtf8());
        sha.addData(rp.isVisible ? ":1:" : ":0:");
        const auto& org = rp.plane.origin();
        const auto& nrm = rp.plane.normal();
        addVec3(Eigen::Vector3d(org.x(), org.y(), org.z()));
        sha.addData(":");
        addVec3(Eigen::Vector3d(nrm.x(), nrm.y(), nrm.z()));
    }
}

bool executeScanDomainOp(CadWorkspaceDocument& ws,
                         const QString& domainTypeId,
                         const QString& name,
                         Model::ParamBag& bag,
                         QString* errorOut)
{
    auto& ss = ws.scanState();
    auto rebindIfLoaded = [&]() {
        if (ws.rawScanMesh() && ws.scanBvh()) ws.setRawScanResources(ws.rawScanMesh(), ws.scanBvh());
    };

    if (domainTypeId == QLatin1String("scan.crop_box")) {
        const Eigen::Vector3d mn = bag.vec3Or(QStringLiteral("minMm"), {-100, -100, -100});
        const Eigen::Vector3d mx = bag.vec3Or(QStringLiteral("maxMm"), {100, 100, 100});
        ss.hasState = true;
        ss.cropActive = bag.boolOr(QStringLiteral("active"), true);
        ss.cropBox.valid = true;
        for (int k = 0; k < 3; ++k) {
            ss.cropBox.min[k] = static_cast<float>(std::min(mn[k], mx[k]));
            ss.cropBox.max[k] = static_cast<float>(std::max(mn[k], mx[k]));
        }
        rebindIfLoaded();
        return true;
    }

    if (domainTypeId == QLatin1String("scan.set_transform")) {
        ss.hasState = true;
        if (bag.boolOr(QStringLiteral("reset"), false)) {
            ss.transform.reset();
            rebindIfLoaded();
            return true;
        }
        if (bag.contains(QStringLiteral("scale"))) {
            ss.transform.scale = std::max(1e-6, bag.lengthOr(QStringLiteral("scale"), ss.transform.scale));
        }
        if (bag.contains(QStringLiteral("rotateXDeg")) ||
            bag.contains(QStringLiteral("rotateYDeg")) ||
            bag.contains(QStringLiteral("rotateZDeg"))) {
            const double rx = bag.angleOr(QStringLiteral("rotateXDeg"), 0.0) * (kPi / 180.0);
            const double ry = bag.angleOr(QStringLiteral("rotateYDeg"), 0.0) * (kPi / 180.0);
            const double rz = bag.angleOr(QStringLiteral("rotateZDeg"), 0.0) * (kPi / 180.0);
            const Eigen::Matrix3d rot =
                (Eigen::AngleAxisd(rz, Eigen::Vector3d::UnitZ()) *
                 Eigen::AngleAxisd(ry, Eigen::Vector3d::UnitY()) *
                 Eigen::AngleAxisd(rx, Eigen::Vector3d::UnitX())).toRotationMatrix();
            ss.transform.alignmentMatrix.block<3, 3>(0, 0) = rot;
        }
        if (bag.contains(QStringLiteral("translationMm"))) {
            ss.transform.alignmentMatrix.block<3, 1>(0, 3) =
                bag.vec3Or(QStringLiteral("translationMm"), Eigen::Vector3d::Zero());
        }
        rebindIfLoaded();
        return true;
    }

    if (domainTypeId == QLatin1String("scan.caliper_scale")) {
        const Eigen::Vector3d pA = bag.vec3Or(QStringLiteral("pointA"), Eigen::Vector3d::Zero());
        const Eigen::Vector3d pB = bag.vec3Or(QStringLiteral("pointB"), Eigen::Vector3d::UnitX());
        const double realDist = bag.lengthOr(QStringLiteral("realDistanceMm"), 100.0);
        const bool isRaw = bag.boolOr(QStringLiteral("pointsAreRaw"), false);
        const Eigen::Vector3d rawA = isRaw ? pA : ss.transform.worldToRaw(pA);
        const Eigen::Vector3d rawB = isRaw ? pB : ss.transform.worldToRaw(pB);
        const auto cres = Scan::computeCaliperScale(rawA, rawB, realDist, ss.transform);
        if (!cres.ok) {
            if (errorOut) *errorOut = QString::fromStdString(cres.errorMessage);
            return false;
        }
        ss.hasState = true;
        ss.transform = cres.updatedTransform;
        bag.setLength(QStringLiteral("computedScaleFactor"), cres.scaleFactor);
        rebindIfLoaded();
        return true;
    }

    if (domainTypeId == QLatin1String("scan.align_321")) {
        const Eigen::Vector3d n1 = bag.vec3Or(QStringLiteral("primaryPlaneNormal"), Eigen::Vector3d::UnitZ());
        const Eigen::Vector3d d2 = bag.vec3Or(QStringLiteral("secondaryAxisDir"), Eigen::Vector3d::UnitX());
        const Eigen::Vector3d org = bag.vec3Or(QStringLiteral("originPoint"), Eigen::Vector3d::Zero());
        const bool flip1 = bag.boolOr(QStringLiteral("flipPrimary"), false);
        const bool flip2 = bag.boolOr(QStringLiteral("flipSecondary"), false);
        const auto ares = Scan::computeAlign321(n1, d2, org, flip1, flip2);
        if (!ares.ok) {
            if (errorOut) *errorOut = QString::fromStdString(ares.errorCode + ": " + ares.errorMessage);
            return false;
        }
        ss.hasState = true;
        ss.transform.alignmentMatrix = ares.alignmentMatrix * ss.transform.alignmentMatrix;
        rebindIfLoaded();
        return true;
    }

    if (domainTypeId == QLatin1String("scan.symmetry_plane")) {
        const Eigen::Vector3d lp = bag.vec3Or(QStringLiteral("leftPoint"), Eigen::Vector3d(-50.0, 0.0, 0.0));
        const Eigen::Vector3d rp = bag.vec3Or(QStringLiteral("rightPoint"), Eigen::Vector3d(50.0, 0.0, 0.0));
        const int iters = bag.intOr(QStringLiteral("icpIterations"), 5);
        const Eigen::Vector3d rawL = ss.transform.worldToRaw(lp);
        const Eigen::Vector3d rawR = ss.transform.worldToRaw(rp);
        const auto sres = Scan::computeSymmetryPlane(
            rawL, rawR,
            ws.rawScanMesh().get(),
            ws.scanBvh().get(),
            (ss.cropActive && ss.cropBox.valid) ? &ss.cropBox : nullptr,
            iters);
        if (!sres.ok) {
            if (errorOut) *errorOut = QString::fromStdString(sres.errorMessage);
            return false;
        }
        const Eigen::Vector3d orgW = ss.transform.rawToWorld(sres.origin);
        const Eigen::Vector3d nrmW = ss.transform.rawNormalToWorld(sres.normal);
        if (nrmW.norm() <= 1e-9) {
            if (errorOut) *errorOut = QStringLiteral("Symmetry plane normal is degenerate.");
            return false;
        }
        const QString plName = name.isEmpty() ? bag.stringOr(QStringLiteral("name"), QStringLiteral("SymmetryPlane")) : name;
        const int plId = ws.partDocument().addReferencePlane(
            plName,
            Geometry::Plane(Geometry::Point3(orgW.x(), orgW.y(), orgW.z()),
                            Geometry::Vector3(nrmW.x(), nrmW.y(), nrmW.z())));
        if (plId <= 0) {
            if (errorOut) *errorOut = QStringLiteral("Failed to register symmetry ReferencePlane.");
            return false;
        }
        ss.hasState = true;
        bag.setInt(QStringLiteral("assignedPlaneId"), plId);
        bag.setLength(QStringLiteral("rmsSymmetryErrorMm"), sres.rmsSymmetryErrorMm);
        return true;
    }

    if (domainTypeId == QLatin1String("scan.clean_islands")) {
        if (!ws.rawScanMesh() || ws.rawScanMesh()->empty()) {
            if (errorOut) *errorOut = QStringLiteral("scan.clean_islands requires a loaded STL scan.");
            return false;
        }
        const double minRatio = bag.lengthOr(QStringLiteral("minIslandRatio"), 0.005);
        const auto minTris = static_cast<std::uint64_t>(std::max(0, bag.intOr(QStringLiteral("minIslandTriangles"), 500)));
        const auto ires = Scan::detectIslands(*ws.rawScanMesh(), minRatio, minTris);
        if (!ires.ok) {
            if (errorOut) *errorOut = QString::fromStdString(ires.errorMessage);
            return false;
        }
        ss.hasState = true;
        ss.hiddenIslandCount = ires.hiddenIslandCount;
        ss.hiddenTriangleCount = ires.hiddenTriangleCount;
        ss.hiddenTriangleFlags = ires.hiddenTriangleFlags;
        bag.setInt(QStringLiteral("hiddenIslandCount"), static_cast<int>(ires.hiddenIslandCount));
        bag.setInt(QStringLiteral("hiddenTriangleCount"), static_cast<int>(ires.hiddenTriangleCount));
        rebindIfLoaded();
        return true;
    }

    if (domainTypeId == QLatin1String("scan.set_live_section")) {
        const bool active = bag.boolOr(QStringLiteral("active"), true);
        const Eigen::Vector3d nrm = bag.vec3Or(QStringLiteral("normal"), ss.liveSectionNormal);
        if (active && (!nrm.allFinite() || nrm.norm() <= 1e-9)) {
            if (errorOut) *errorOut = QStringLiteral("scan.set_live_section requires a non-zero plane normal.");
            return false;
        }
        ss.hasState = true;
        ss.liveSectionActive = active;
        ss.liveSectionAutoClip = bag.boolOr(QStringLiteral("autoClip"), ss.liveSectionAutoClip);
        ss.liveSectionOrigin = bag.vec3Or(QStringLiteral("originMm"), ss.liveSectionOrigin);
        if (nrm.norm() > 1e-9) ss.liveSectionNormal = nrm.normalized();
        return true;
    }

    if (domainTypeId == QLatin1String("scan.add_datum")) {
        const QString dKind = bag.stringOr(QStringLiteral("datumKind"), QStringLiteral("Point"));
        const bool visible = bag.boolOr(QStringLiteral("visible"), true);
        bool addedAny = false;
        if (dKind.contains(QLatin1String("Point"), Qt::CaseInsensitive) || bag.contains(QStringLiteral("pointMm"))) {
            const Eigen::Vector3d pos = bag.vec3Or(QStringLiteral("pointMm"), Eigen::Vector3d::Zero());
            if (!pos.allFinite()) {
                if (errorOut) *errorOut = QStringLiteral("Non-finite datum point position.");
                return false;
            }
            const QString ptName = name.isEmpty()
                ? bag.stringOr(QStringLiteral("pointName"), QStringLiteral("DatumPoint_%1").arg(ss.datumPoints.size() + 1))
                : name;
            ss.datumPoints.push_back({ptName, pos, visible});
            addedAny = true;
        }
        if (dKind.contains(QLatin1String("Axis"), Qt::CaseInsensitive) ||
            (bag.contains(QStringLiteral("axisP1Mm")) && bag.contains(QStringLiteral("axisP2Mm")))) {
            const Eigen::Vector3d p1 = bag.vec3Or(QStringLiteral("axisP1Mm"), Eigen::Vector3d::Zero());
            const Eigen::Vector3d p2 = bag.vec3Or(QStringLiteral("axisP2Mm"), Eigen::Vector3d(0.0, 0.0, 50.0));
            if (!p1.allFinite() || !p2.allFinite() || (p2 - p1).norm() <= 1e-9) {
                if (errorOut) *errorOut = QStringLiteral("Degenerate zero-length datum axis.");
                return false;
            }
            const QString axName = bag.stringOr(
                QStringLiteral("axisName"),
                name.isEmpty() ? QStringLiteral("DatumAxis_%1").arg(ss.datumAxes.size() + 1) : (name + QStringLiteral("_Axis")));
            ss.datumAxes.push_back({axName, p1, p2, visible});
            addedAny = true;
        }
        if (!addedAny) {
            if (errorOut) *errorOut = QStringLiteral("scan.add_datum requires pointMm and/or axisP1Mm+axisP2Mm.");
            return false;
        }
        return true;
    }

    if (errorOut) *errorOut = QStringLiteral("Unsupported Scan WorkspaceDomainOp '%1'").arg(domainTypeId);
    return false;
}

} // namespace TubeCAD::Workspace::detail
