// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2SurfaceCageCodec.cpp
// Layer 2 SubDCage, FaceProvenance, ProjectionCurves & streaming QtZlib zip-bomb guarded cachedBrepZ codec.
#include "ProjectSerializerV2SurfaceCageCodec.h"
#include "ProjectSerializerV2Codec.h"

#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <Standard_Failure.hxx>

#include <QByteArray>
#include <QtZlib/zlib.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace TubeCAD::Model::detail {

namespace {

constexpr size_t kMaxCachedBrepBytes = 64ULL * 1024ULL * 1024ULL; // 64 MiB hard cap (GB-SF-NEG-06)
constexpr double kMaxDecompressRatio = 100.0;                     // 100x hard cap (GB-SF-NEG-06)

} // namespace

bool encodeCachedBrepZ(const TopoDS_Shape& shape, QString& outBase64)
{
    outBase64.clear();
    if (shape.IsNull()) return false;
    try {
        std::ostringstream oss(std::ios::out | std::ios::binary);
        BRepTools::Write(shape, oss);
        const std::string raw = oss.str();
        if (raw.empty() || raw.size() > kMaxCachedBrepBytes) return false;
        const QByteArray compressed = qCompress(
            reinterpret_cast<const uchar*>(raw.data()), static_cast<int>(raw.size()), 6);
        if (compressed.isEmpty()) return false;
        outBase64 = QString::fromLatin1(compressed.toBase64());
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

// Streaming zlib inflate with hard byte cap (<= 64 MiB) & expansion-ratio cap (<= 100x).
// Never trusts the 4-byte qCompress uncompressed-length header (catches forged-header zip-bombs!).
bool decodeCachedBrepZGuarded(const QString& b64, TopoDS_Shape& outShape, QString& outReason)
{
    outShape = TopoDS_Shape();
    if (b64.isEmpty()) {
        outReason = QStringLiteral("Empty cachedBrepZ payload.");
        return false;
    }
    const auto b64Decoded = QByteArray::fromBase64Encoding(
        b64.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    if (!b64Decoded || b64Decoded.decoded.size() <= 4) {
        outReason = QStringLiteral("Invalid Base64 or truncated cachedBrepZ payload.");
        return false;
    }
    const QByteArray& comp = b64Decoded.decoded;

    const unsigned char* zSrc = reinterpret_cast<const unsigned char*>(comp.constData()) + 4;
    const size_t zLen = static_cast<size_t>(comp.size() - 4);
    const size_t ratioLimitBytes = static_cast<size_t>(
        std::min(static_cast<double>(kMaxCachedBrepBytes),
                 kMaxDecompressRatio * static_cast<double>(zLen)));

    z_stream zs{};
    if (inflateInit(&zs) != Z_OK) {
        outReason = QStringLiteral("zlib inflateInit failed.");
        return false;
    }

    zs.next_in = const_cast<Bytef*>(zSrc);
    zs.avail_in = static_cast<uInt>(zLen);

    std::string inflated;
    unsigned char chunk[65536];
    int ret = Z_OK;
    while (ret == Z_OK) {
        zs.next_out = chunk;
        zs.avail_out = static_cast<uInt>(sizeof(chunk));
        ret = inflate(&zs, Z_NO_FLUSH);
        if (ret != Z_OK && ret != Z_STREAM_END) {
            inflateEnd(&zs);
            outReason = QStringLiteral("Corrupt zlib stream in cachedBrepZ.");
            return false;
        }
        const size_t produced = sizeof(chunk) - static_cast<size_t>(zs.avail_out);
        if (inflated.size() + produced > kMaxCachedBrepBytes) {
            inflateEnd(&zs);
            outReason = QStringLiteral("cachedBrepZ exceeded 64 MiB decompressed cap.");
            return false;
        }
        if (inflated.size() + produced > ratioLimitBytes) {
            inflateEnd(&zs);
            outReason = QStringLiteral("cachedBrepZ exceeded 100x compression ratio cap.");
            return false;
        }
        inflated.append(reinterpret_cast<const char*>(chunk), produced);
    }
    inflateEnd(&zs);
    if (ret != Z_STREAM_END || inflated.empty()) {
        outReason = QStringLiteral("Incomplete zlib stream in cachedBrepZ.");
        return false;
    }

    try {
        std::istringstream iss(inflated, std::ios::in | std::ios::binary);
        BRep_Builder builder;
        TopoDS_Shape shape;
        BRepTools::Read(shape, iss, builder);
        if (shape.IsNull()) {
            outReason = QStringLiteral("BRepTools::Read returned null shape.");
            return false;
        }
        outShape = shape;
        return true;
    } catch (const Standard_Failure&) {
        outReason = QStringLiteral("OCCT exception reading cachedBrepZ.");
        return false;
    }
}

QJsonObject serializeSubDCage(const SubDCore::SubDCage& cage)
{
    QJsonObject obj;
    QJsonArray verts;
    for (const auto& v : cage.vertices()) {
        verts.append(v.x());
        verts.append(v.y());
        verts.append(v.z());
    }
    obj[QStringLiteral("verticesFlat")] = verts;

    QJsonArray faces;
    for (const auto& f : cage.faces()) {
        QJsonArray fa;
        for (int vi : f) fa.append(vi);
        faces.append(fa);
    }
    obj[QStringLiteral("faces")] = faces;
    obj[QStringLiteral("faceBoundaryGroups")] = intVectorToJson(cage.faceBoundaryGroups());

    if (!cage.edgeCreases().empty()) {
        QJsonArray creases;
        std::vector<std::pair<uint64_t, double>> sorted(cage.edgeCreases().begin(), cage.edgeCreases().end());
        std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& [k, s] : sorted) {
            const auto [v0, v1] = SubDCore::SubDCage::unpackEdgeKey(k);
            creases.append(QJsonArray{v0, v1, s});
        }
        obj[QStringLiteral("edgeCreases")] = creases;
    }
    if (!cage.edgeBoundaryTags().empty()) {
        QJsonArray tags;
        for (const auto& [k, tag] : cage.edgeBoundaryTags()) {
            const auto [v0, v1] = SubDCore::SubDCage::unpackEdgeKey(k);
            tags.append(QJsonArray{v0, v1, tag});
        }
        obj[QStringLiteral("edgeBoundaryTags")] = tags;
    }
    if (!cage.pinnedVertices().empty()) {
        std::vector<int> pv(cage.pinnedVertices().begin(), cage.pinnedVertices().end());
        std::sort(pv.begin(), pv.end());
        obj[QStringLiteral("pinnedVertices")] = intVectorToJson(pv);
    }
    if (!cage.freePullVertices().empty()) {
        std::vector<int> fv(cage.freePullVertices().begin(), cage.freePullVertices().end());
        std::sort(fv.begin(), fv.end());
        obj[QStringLiteral("freePullVertices")] = intVectorToJson(fv);
    }
    return obj;
}

bool deserializeSubDCage(const QJsonObject& obj, SubDCore::SubDCage& outCage, QString* errorOut)
{
    outCage.clear();
    const QJsonArray verts = obj.value(QStringLiteral("verticesFlat")).toArray();
    if (verts.size() % 3 != 0) {
        if (errorOut) *errorOut = QStringLiteral("Invalid SubDCage verticesFlat length.");
        return false;
    }
    for (int i = 0; i < verts.size(); i += 3) {
        const double x = verts[i].toDouble(std::numeric_limits<double>::quiet_NaN());
        const double y = verts[i + 1].toDouble(std::numeric_limits<double>::quiet_NaN());
        const double z = verts[i + 2].toDouble(std::numeric_limits<double>::quiet_NaN());
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
            if (errorOut) *errorOut = QStringLiteral("Non-finite vertex in SubDCage.");
            return false;
        }
        outCage.addVertex({x, y, z});
    }

    const QJsonArray faces = obj.value(QStringLiteral("faces")).toArray();
    const QJsonArray groups = obj.value(QStringLiteral("faceBoundaryGroups")).toArray();
    for (int i = 0; i < faces.size(); ++i) {
        const QJsonArray fa = faces[i].toArray();
        std::vector<int> fv;
        fv.reserve(static_cast<size_t>(fa.size()));
        for (const QJsonValue& v : fa) fv.push_back(v.toInt(-1));
        const int g = (i < groups.size()) ? groups[i].toInt(0) : 0;
        outCage.addFace(fv, g);
    }
    for (const QJsonValue& cv : obj.value(QStringLiteral("edgeCreases")).toArray()) {
        const QJsonArray ca = cv.toArray();
        if (ca.size() == 3) outCage.setEdgeCrease(ca[0].toInt(-1), ca[1].toInt(-1), ca[2].toDouble(0.0));
    }
    for (const QJsonValue& tv : obj.value(QStringLiteral("edgeBoundaryTags")).toArray()) {
        const QJsonArray ta = tv.toArray();
        if (ta.size() == 3) outCage.setEdgeBoundaryTag(ta[0].toInt(-1), ta[1].toInt(-1), ta[2].toInt(0));
    }
    for (const QJsonValue& pv : obj.value(QStringLiteral("pinnedVertices")).toArray()) {
        outCage.setVertexPinned(pv.toInt(-1), true);
    }
    for (const QJsonValue& fv : obj.value(QStringLiteral("freePullVertices")).toArray()) {
        outCage.setVertexFreePull(fv.toInt(-1), true);
    }
    return true;
}

QJsonObject serializeProjPlane(const SurfaceBRep::ProjectionPlaneFrame& pf)
{
    return QJsonObject{
        {QStringLiteral("origin"), vec3ToJson(pf.origin.x(), pf.origin.y(), pf.origin.z())},
        {QStringLiteral("uAxis"), vec3ToJson(pf.uAxis.x(), pf.uAxis.y(), pf.uAxis.z())},
        {QStringLiteral("normal"), vec3ToJson(pf.normal.x(), pf.normal.y(), pf.normal.z())}
    };
}

bool deserializeProjPlane(const QJsonObject& obj, SurfaceBRep::ProjectionPlaneFrame& out)
{
    double ox = 0, oy = 0, oz = 0, ux = 1, uy = 0, uz = 0, nx = 0, ny = 0, nz = 1;
    if (!jsonToVec3(obj.value(QStringLiteral("origin")), ox, oy, oz) ||
        !jsonToVec3(obj.value(QStringLiteral("uAxis")), ux, uy, uz) ||
        !jsonToVec3(obj.value(QStringLiteral("normal")), nx, ny, nz)) {
        return false;
    }
    out = SurfaceBRep::ProjectionPlaneFrame::fromOriginUNormal({ox, oy, oz}, {ux, uy, uz}, {nx, ny, nz});
    return out.isValid();
}

QJsonArray serializeCurves2D(const std::vector<SurfaceBRep::SketchCurve2D>& curves)
{
    QJsonArray arr;
    for (const auto& c : curves) {
        QJsonArray pts;
        for (const auto& p : c.points) { pts.append(p.x()); pts.append(p.y()); }
        arr.append(QJsonObject{{QStringLiteral("closed"), c.closed}, {QStringLiteral("pts"), pts}});
    }
    return arr;
}

std::vector<SurfaceBRep::SketchCurve2D> deserializeCurves2D(const QJsonArray& arr)
{
    std::vector<SurfaceBRep::SketchCurve2D> out;
    for (const QJsonValue& cv : arr) {
        const QJsonObject co = cv.toObject();
        const QJsonArray pts = co.value(QStringLiteral("pts")).toArray();
        SurfaceBRep::SketchCurve2D c;
        c.closed = co.value(QStringLiteral("closed")).toBool(false);
        for (int i = 0; i + 1 < pts.size(); i += 2) {
            c.points.emplace_back(pts[i].toDouble(0.0), pts[i + 1].toDouble(0.0));
        }
        if (c.points.size() >= 2ULL) out.push_back(std::move(c));
    }
    return out;
}

QJsonArray serializeProvenance(const SurfaceBRep::FaceProvenanceMap& prov)
{
    QJsonArray arr;
    for (const auto& e : prov) {
        arr.append(QJsonArray{e.faceIndex, e.packedGroup, intVectorToJson(e.baseFaceIds)});
    }
    return arr;
}

SurfaceBRep::FaceProvenanceMap deserializeProvenance(const QJsonArray& arr)
{
    SurfaceBRep::FaceProvenanceMap out;
    out.reserve(static_cast<size_t>(arr.size()));
    for (const QJsonValue& v : arr) {
        const QJsonArray a = v.toArray();
        if (a.size() != 3) continue;
        SurfaceBRep::FaceProvenanceEntry e;
        e.faceIndex = a[0].toInt(0);
        e.packedGroup = a[1].toInt(0);
        e.skinLayer = SubDCore::SubDCage::unpackSkinLayer(e.packedGroup);
        e.userRegionId = SubDCore::SubDCage::unpackUserRegion(e.packedGroup);
        for (const QJsonValue& bv : a[2].toArray()) e.baseFaceIds.push_back(bv.toInt(-1));
        e.primaryBaseFaceId = e.baseFaceIds.empty() ? -1 : e.baseFaceIds.front();
        out.push_back(std::move(e));
    }
    return out;
}

} // namespace TubeCAD::Model::detail
