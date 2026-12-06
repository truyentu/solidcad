// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2ScanCodec.cpp
#include "ProjectSerializerV2Codec.h"

#include <BRepCheck_Analyzer.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_FormatVersion.hxx>

#include <QByteArray>

#include <climits>
#include <cmath>
#include <cstdint>
#include <exception>
#include <sstream>
#include <string>

namespace TubeCAD::Model::detail {

namespace {

constexpr qsizetype kMaxInlineBrepBytes = 32 * 1024 * 1024;
constexpr qsizetype kMaxInlineBrepBase64Chars = 48 * 1024 * 1024;
constexpr qsizetype kMaxHiddenMaskTriangles = 32 * 1024 * 1024;
constexpr qsizetype kMaxHiddenMaskBase64Chars = 48 * 1024 * 1024;

void setErr(QString* out, const QString& msg) { if (out) *out = msg; }

bool readStrictUint64(const QJsonObject& obj, const QString& key, std::uint64_t& out,
                      std::uint64_t defaultVal, QString* errorOut)
{
    if (!obj.contains(key)) { out = defaultVal; return true; }
    const QJsonValue v = obj.value(key);
    if (!v.isDouble()) {
        setErr(errorOut, QStringLiteral("Field '%1' must be a non-negative integer.").arg(key));
        return false;
    }
    const double d = v.toDouble();
    if (!std::isfinite(d) || d < 0.0 || std::trunc(d) != d || d > 9007199254740991.0) {
        setErr(errorOut, QStringLiteral("Field '%1' is out of safe integer range.").arg(key));
        return false;
    }
    out = static_cast<std::uint64_t>(d);
    return true;
}

} // namespace

QJsonObject topoRefToJson(const TopoRef& tr)
{
    auto faceKeyToJson = [](const SemanticFaceKey& k) {
        QJsonObject ko{
            {QStringLiteral("creatorFeatureId"), k.creatorFeatureId},
            {QStringLiteral("role"), topoRoleToString(k.role)},
            {QStringLiteral("profileIndex"), k.profileIndex},
            {QStringLiteral("sketchEntityId"), k.sketchEntityId}
        };
        if (k.instanceIndex >= 0) ko[QStringLiteral("instanceIndex")] = k.instanceIndex;
        return ko;
    };
    QJsonObject obj{
        {QStringLiteral("schemaVer"), tr.schemaVer},
        {QStringLiteral("bodyId"), tr.bodyId},
        {QStringLiteral("creatorFeatureId"), tr.creatorFeatureId},
        {QStringLiteral("role"), topoRoleToString(tr.role)},
        {QStringLiteral("profileIndex"), tr.profileIndex},
        {QStringLiteral("sketchEntityId"), tr.sketchEntityId},
        {QStringLiteral("localEdgeIndex"), tr.localEdgeIndex},
        {QStringLiteral("geomKind"), static_cast<int>(tr.geomKind)},
        {QStringLiteral("convexity"), static_cast<int>(tr.convexity)},
        {QStringLiteral("isClosedLoop"), tr.isClosedLoop},
        {QStringLiteral("curveRadius"), tr.curveRadius},
        {QStringLiteral("centroid"), vec3ToJson(tr.centroid[0], tr.centroid[1], tr.centroid[2])},
        {QStringLiteral("normal"), vec3ToJson(tr.normal[0], tr.normal[1], tr.normal[2])},
        {QStringLiteral("areaOrLength"), tr.areaOrLength}
    };
    if (tr.instanceIndex >= 0) obj[QStringLiteral("instanceIndex")] = tr.instanceIndex;
    if (tr.hasBboxNormalized) {
        obj[QStringLiteral("bboxNormalizedCentroid")] = vec3ToJson(
            tr.bboxNormalizedCentroid[0], tr.bboxNormalizedCentroid[1], tr.bboxNormalizedCentroid[2]);
    }
    if (tr.adjFaceA.creatorFeatureId >= 0) {
        obj[QStringLiteral("adjFaceA")] = faceKeyToJson(tr.adjFaceA);
    }
    if (tr.adjFaceB.creatorFeatureId >= 0) {
        obj[QStringLiteral("adjFaceB")] = faceKeyToJson(tr.adjFaceB);
    }
    return obj;
}

bool jsonToTopoRef(const QJsonObject& to, TopoRef& tr, QString* errorOut)
{
    tr = TopoRef{};
    int geomKindInt = 0;
    int convInt = 0;
    if (!readStrictInt(to, QStringLiteral("schemaVer"), tr.schemaVer, false, 1, errorOut) ||
        !readStrictInt(to, QStringLiteral("bodyId"), tr.bodyId, false, 0, errorOut) ||
        !readStrictInt(to, QStringLiteral("creatorFeatureId"), tr.creatorFeatureId, false, -1, errorOut) ||
        !readStrictInt(to, QStringLiteral("profileIndex"), tr.profileIndex, false, -1, errorOut) ||
        !readStrictInt(to, QStringLiteral("instanceIndex"), tr.instanceIndex, false, -1, errorOut) ||
        !readStrictInt(to, QStringLiteral("sketchEntityId"), tr.sketchEntityId, false, -1, errorOut) ||
        !readStrictInt(to, QStringLiteral("localEdgeIndex"), tr.localEdgeIndex, false, 0, errorOut) ||
        !readStrictInt(to, QStringLiteral("geomKind"), geomKindInt, false, 0, errorOut) ||
        !readStrictInt(to, QStringLiteral("convexity"), convInt, false, 0, errorOut) ||
        !readFiniteDouble(to, QStringLiteral("curveRadius"), tr.curveRadius, false, 0.0, errorOut) ||
        !readFiniteDouble(to, QStringLiteral("areaOrLength"), tr.areaOrLength, false, 0.0, errorOut)) {
        return false;
    }
    if (geomKindInt >= 0 && geomKindInt <= static_cast<int>(TopoGeomKind::OtherCurve)) {
        tr.geomKind = static_cast<TopoGeomKind>(geomKindInt);
    }
    if (convInt >= 0 && convInt <= static_cast<int>(DihedralConvexity::Smooth)) {
        tr.convexity = static_cast<DihedralConvexity>(convInt);
    }
    tr.isClosedLoop = to.value(QStringLiteral("isClosedLoop")).toBool(false);
    if (!parseTopoRole(to.value(QStringLiteral("role")).toString(), tr.role)) {
        setErr(errorOut, QStringLiteral("Invalid TopoRole '%1'.").arg(to.value(QStringLiteral("role")).toString()));
        return false;
    }
    if (to.contains(QStringLiteral("centroid")) &&
        !jsonToVec3(to.value(QStringLiteral("centroid")), tr.centroid[0], tr.centroid[1], tr.centroid[2])) {
        setErr(errorOut, QStringLiteral("Invalid centroid vector in TopoRef."));
        return false;
    }
    if (to.contains(QStringLiteral("normal")) &&
        !jsonToVec3(to.value(QStringLiteral("normal")), tr.normal[0], tr.normal[1], tr.normal[2])) {
        setErr(errorOut, QStringLiteral("Invalid normal vector in TopoRef."));
        return false;
    }
    if (to.contains(QStringLiteral("bboxNormalizedCentroid"))) {
        if (!jsonToVec3(to.value(QStringLiteral("bboxNormalizedCentroid")),
                        tr.bboxNormalizedCentroid[0], tr.bboxNormalizedCentroid[1], tr.bboxNormalizedCentroid[2])) {
            setErr(errorOut, QStringLiteral("Invalid bboxNormalizedCentroid in TopoRef."));
            return false;
        }
        tr.hasBboxNormalized = true;
    }
    auto parseFaceKey = [&](const QString& keyName, SemanticFaceKey& outKey) -> bool {
        if (!to.contains(keyName)) return true;
        if (!to.value(keyName).isObject()) return false;
        const QJsonObject ko = to.value(keyName).toObject();
        return readStrictInt(ko, QStringLiteral("creatorFeatureId"), outKey.creatorFeatureId, false, -1, errorOut) &&
               parseTopoRole(ko.value(QStringLiteral("role")).toString(QStringLiteral("GenericFace")), outKey.role) &&
               readStrictInt(ko, QStringLiteral("profileIndex"), outKey.profileIndex, false, -1, errorOut) &&
               readStrictInt(ko, QStringLiteral("instanceIndex"), outKey.instanceIndex, false, -1, errorOut) &&
               readStrictInt(ko, QStringLiteral("sketchEntityId"), outKey.sketchEntityId, false, -1, errorOut);
    };
    if (!parseFaceKey(QStringLiteral("adjFaceA"), tr.adjFaceA) ||
        !parseFaceKey(QStringLiteral("adjFaceB"), tr.adjFaceB)) {
        setErr(errorOut, QStringLiteral("Invalid adjFace key in TopoRef."));
        return false;
    }
    return true;
}

QJsonArray intVectorToJson(const std::vector<int>& values)
{
    QJsonArray arr;
    for (int v : values) arr.append(v);
    return arr;
}

bool jsonToNonNegIntVector(const QJsonValue& val, std::vector<int>& out, QString* errorOut)
{
    out.clear();
    if (!val.isArray()) {
        setErr(errorOut, QStringLiteral("Expected integer array."));
        return false;
    }
    for (const QJsonValue& elem : val.toArray()) {
        if (!elem.isDouble()) {
            setErr(errorOut, QStringLiteral("Array element must be a non-negative integer."));
            return false;
        }
        const double d = elem.toDouble();
        if (!std::isfinite(d) || std::trunc(d) != d || d < 0.0 || d > static_cast<double>(INT_MAX)) {
            setErr(errorOut, QStringLiteral("Array integer out of valid range."));
            return false;
        }
        out.push_back(static_cast<int>(d));
    }
    return true;
}

bool encodeInlineBrepSolid(const TopoDS_Shape& shape, QString& outBase64)
{
    outBase64.clear();
    if (shape.IsNull()) return false;
    try {
        std::ostringstream oss(std::ios::binary);
        BRepTools::Write(shape, oss, Standard_False, Standard_False, TopTools_FormatVersion_CURRENT);
        const std::string brep = oss.str();
        if (brep.empty() || brep.size() > static_cast<size_t>(kMaxInlineBrepBytes)) return false;
        const QByteArray compressed = qCompress(
            QByteArray::fromRawData(brep.data(), static_cast<qsizetype>(brep.size())), 6);
        if (compressed.isEmpty()) return false;
        const QByteArray b64 = compressed.toBase64();
        if (b64.size() > kMaxInlineBrepBase64Chars) return false;
        outBase64 = QString::fromLatin1(b64);
        return true;
    } catch (const Standard_Failure&) {
        return false;
    } catch (const std::exception&) {
        return false;
    }
}

bool decodeInlineBrepSolid(const QJsonValue& value, const QString& contextLabel,
                           TopoDS_Shape& outShape, QString* errorOut)
{
    if (!value.isString()) {
        setErr(errorOut, QStringLiteral("inlineBrepZ must be a string on %1.").arg(contextLabel));
        return false;
    }
    const QString b64 = value.toString();
    if (b64.isEmpty() || b64.size() > kMaxInlineBrepBase64Chars) {
        setErr(errorOut, QStringLiteral("inlineBrepZ length out of bounds on %1.").arg(contextLabel));
        return false;
    }
    const auto decoded = QByteArray::fromBase64Encoding(
        b64.toLatin1(), QByteArray::Base64Option::AbortOnBase64DecodingErrors);
    if (decoded.decodingStatus != QByteArray::Base64DecodingStatus::Ok) {
        setErr(errorOut, QStringLiteral("Invalid Base64 in inlineBrepZ on %1.").arg(contextLabel));
        return false;
    }
    const QByteArray& compressed = decoded.decoded;
    if (compressed.size() < 6 || compressed.size() > kMaxInlineBrepBytes + 1024) {
        setErr(errorOut, QStringLiteral("Truncated or oversized inlineBrepZ payload on %1.").arg(contextLabel));
        return false;
    }
    const uint32_t expectedLen =
        (static_cast<uint32_t>(static_cast<uint8_t>(compressed[0])) << 24U) |
        (static_cast<uint32_t>(static_cast<uint8_t>(compressed[1])) << 16U) |
        (static_cast<uint32_t>(static_cast<uint8_t>(compressed[2])) << 8U) |
        static_cast<uint32_t>(static_cast<uint8_t>(compressed[3]));
    if (expectedLen == 0U || expectedLen > static_cast<uint32_t>(kMaxInlineBrepBytes)) {
        setErr(errorOut, QStringLiteral("inlineBrepZ uncompressed length (%1) exceeds limit on %2.")
            .arg(expectedLen).arg(contextLabel));
        return false;
    }
    QByteArray raw;
    try {
        raw = qUncompress(compressed);
    } catch (const std::exception& ex) {
        setErr(errorOut, QStringLiteral("inlineBrepZ decompression error on %1: %2")
            .arg(contextLabel, QString::fromUtf8(ex.what())));
        return false;
    }
    if (raw.isEmpty() || raw.size() > kMaxInlineBrepBytes ||
        static_cast<uint32_t>(raw.size()) != expectedLen) {
        setErr(errorOut, QStringLiteral("Invalid or header-mismatched inlineBrepZ data on %1.").arg(contextLabel));
        return false;
    }
    try {
        std::istringstream iss(std::string(raw.constData(), static_cast<size_t>(raw.size())), std::ios::binary);
        TopoDS_Shape shape;
        BRep_Builder builder;
        BRepTools::Read(shape, iss, builder);
        if (shape.IsNull() || !TopExp_Explorer(shape, TopAbs_SOLID).More()) {
            setErr(errorOut, QStringLiteral("inlineBrepZ contains no valid solid on %1.").arg(contextLabel));
            return false;
        }
        if (BRepCheck_Analyzer(shape).IsValid() != Standard_True) {
            setErr(errorOut, QStringLiteral("inlineBrepZ solid failed B-Rep validity check on %1.").arg(contextLabel));
            return false;
        }
        outShape = shape;
        return true;
    } catch (const Standard_Failure& ex) {
        setErr(errorOut, QStringLiteral("OCCT inlineBrepZ decode error on %1: %2")
            .arg(contextLabel, QString::fromLatin1(ex.GetMessageString())));
        return false;
    } catch (const std::exception& ex) {
        setErr(errorOut, QStringLiteral("inlineBrepZ decode error on %1: %2")
            .arg(contextLabel, QString::fromUtf8(ex.what())));
        return false;
    }
}

QJsonObject serializeScanState(const ProjectScanStateV2& st)
{
    QJsonObject obj;
    obj[QStringLiteral("hasState")] = st.hasState;
    obj[QStringLiteral("scale")] = st.transform.scale;

    QJsonArray mat;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            mat.append(st.transform.alignmentMatrix(r, c));
        }
    }
    obj[QStringLiteral("alignmentMatrix")] = mat;
    obj[QStringLiteral("cropActive")] = st.cropActive;
    obj[QStringLiteral("cropBox")] = QJsonObject{
        {QStringLiteral("valid"), st.cropBox.valid},
        {QStringLiteral("min"), vec3ToJson(st.cropBox.min[0], st.cropBox.min[1], st.cropBox.min[2])},
        {QStringLiteral("max"), vec3ToJson(st.cropBox.max[0], st.cropBox.max[1], st.cropBox.max[2])}
    };
    obj[QStringLiteral("hiddenIslandCount")] = static_cast<qint64>(st.hiddenIslandCount);
    obj[QStringLiteral("hiddenTriangleCount")] = static_cast<qint64>(st.hiddenTriangleCount);
    if (!st.hiddenTriangleFlags.empty() &&
        st.hiddenTriangleFlags.size() <= static_cast<size_t>(kMaxHiddenMaskTriangles)) {
        QByteArray raw(static_cast<qsizetype>(st.hiddenTriangleFlags.size()), '\0');
        for (size_t i = 0; i < st.hiddenTriangleFlags.size(); ++i) {
            raw[static_cast<qsizetype>(i)] = (st.hiddenTriangleFlags[i] != 0) ? '\x01' : '\x00';
        }
        const QByteArray compressed = qCompress(raw, 6);
        const QByteArray b64 = compressed.toBase64();
        if (!compressed.isEmpty() && b64.size() <= kMaxHiddenMaskBase64Chars) {
            obj[QStringLiteral("hiddenMaskLen")] = static_cast<qint64>(st.hiddenTriangleFlags.size());
            obj[QStringLiteral("hiddenMaskZ")] = QString::fromLatin1(b64);
        }
    }

    obj[QStringLiteral("liveSection")] = QJsonObject{
        {QStringLiteral("active"), st.liveSectionActive},
        {QStringLiteral("autoClip"), st.liveSectionAutoClip},
        {QStringLiteral("origin"), vec3ToJson(st.liveSectionOrigin.x(), st.liveSectionOrigin.y(), st.liveSectionOrigin.z())},
        {QStringLiteral("normal"), vec3ToJson(st.liveSectionNormal.x(), st.liveSectionNormal.y(), st.liveSectionNormal.z())}
    };

    QJsonArray pts;
    for (const auto& pt : st.datumPoints) {
        pts.append(QJsonObject{
            {QStringLiteral("name"), pt.name},
            {QStringLiteral("position"), vec3ToJson(pt.position.x(), pt.position.y(), pt.position.z())},
            {QStringLiteral("visible"), pt.visible}
        });
    }
    obj[QStringLiteral("datumPoints")] = pts;

    QJsonArray axes;
    for (const auto& ax : st.datumAxes) {
        axes.append(QJsonObject{
            {QStringLiteral("name"), ax.name},
            {QStringLiteral("p1"), vec3ToJson(ax.p1.x(), ax.p1.y(), ax.p1.z())},
            {QStringLiteral("p2"), vec3ToJson(ax.p2.x(), ax.p2.y(), ax.p2.z())},
            {QStringLiteral("visible"), ax.visible}
        });
    }
    obj[QStringLiteral("datumAxes")] = axes;
    return obj;
}

bool deserializeScanState(const QJsonObject& obj, ProjectScanStateV2& out, QString* errorOut)
{
    ProjectScanStateV2 st;
    if (obj.contains(QStringLiteral("hasState")) && !obj.value(QStringLiteral("hasState")).isBool()) {
        setErr(errorOut, QStringLiteral("scanState.hasState must be a boolean."));
        return false;
    }
    if (obj.contains(QStringLiteral("cropActive")) && !obj.value(QStringLiteral("cropActive")).isBool()) {
        setErr(errorOut, QStringLiteral("scanState.cropActive must be a boolean."));
        return false;
    }
    st.hasState = obj.value(QStringLiteral("hasState")).toBool(!obj.isEmpty());

    if (!readFiniteDouble(obj, QStringLiteral("scale"), st.transform.scale, false, 1.0, errorOut)) {
        return false;
    }
    if (obj.contains(QStringLiteral("alignmentMatrix"))) {
        if (!obj.value(QStringLiteral("alignmentMatrix")).isArray()) {
            setErr(errorOut, QStringLiteral("scanState.alignmentMatrix must be a 16-number array."));
            return false;
        }
        const QJsonArray mat = obj.value(QStringLiteral("alignmentMatrix")).toArray();
        if (mat.size() != 16) {
            setErr(errorOut, QStringLiteral("scanState.alignmentMatrix must have 16 elements."));
            return false;
        }
        for (int i = 0; i < 16; ++i) {
            if (!mat[i].isDouble() || !std::isfinite(mat[i].toDouble())) {
                setErr(errorOut, QStringLiteral("Non-finite element in scanState.alignmentMatrix."));
                return false;
            }
            st.transform.alignmentMatrix(i / 4, i % 4) = mat[i].toDouble();
        }
    }
    if (!st.transform.isValid()) {
        setErr(errorOut, QStringLiteral("Singular or invalid ScanTransform in scanState."));
        return false;
    }

    st.cropActive = obj.value(QStringLiteral("cropActive")).toBool(false);
    if (obj.contains(QStringLiteral("cropBox"))) {
        if (!obj.value(QStringLiteral("cropBox")).isObject()) {
            setErr(errorOut, QStringLiteral("scanState.cropBox must be an object."));
            return false;
        }
        const QJsonObject cb = obj.value(QStringLiteral("cropBox")).toObject();
        st.cropBox.valid = cb.value(QStringLiteral("valid")).toBool(false);
        double minX = 0, minY = 0, minZ = 0, maxX = 0, maxY = 0, maxZ = 0;
        if (cb.contains(QStringLiteral("min")) && !jsonToVec3(cb.value(QStringLiteral("min")), minX, minY, minZ)) {
            setErr(errorOut, QStringLiteral("Invalid scanState.cropBox.min."));
            return false;
        }
        if (cb.contains(QStringLiteral("max")) && !jsonToVec3(cb.value(QStringLiteral("max")), maxX, maxY, maxZ)) {
            setErr(errorOut, QStringLiteral("Invalid scanState.cropBox.max."));
            return false;
        }
        st.cropBox.min[0] = static_cast<float>(minX);
        st.cropBox.min[1] = static_cast<float>(minY);
        st.cropBox.min[2] = static_cast<float>(minZ);
        st.cropBox.max[0] = static_cast<float>(maxX);
        st.cropBox.max[1] = static_cast<float>(maxY);
        st.cropBox.max[2] = static_cast<float>(maxZ);
        if (st.cropActive && (!st.cropBox.valid || minX > maxX || minY > maxY || minZ > maxZ)) {
            setErr(errorOut, QStringLiteral("Active scanState.cropBox has inverted or invalid bounds."));
            return false;
        }
    }

    if (!readStrictUint64(obj, QStringLiteral("hiddenIslandCount"), st.hiddenIslandCount, 0ULL, errorOut) ||
        !readStrictUint64(obj, QStringLiteral("hiddenTriangleCount"), st.hiddenTriangleCount, 0ULL, errorOut)) {
        return false;
    }

    if (obj.contains(QStringLiteral("hiddenMaskZ"))) {
        std::uint64_t maskLen = 0;
        if (!readStrictUint64(obj, QStringLiteral("hiddenMaskLen"), maskLen, 0ULL, errorOut) ||
            maskLen == 0ULL || maskLen > static_cast<std::uint64_t>(kMaxHiddenMaskTriangles) ||
            !obj.value(QStringLiteral("hiddenMaskZ")).isString()) {
            setErr(errorOut, QStringLiteral("Invalid hiddenMaskLen or hiddenMaskZ in scanState."));
            return false;
        }
        const QString b64 = obj.value(QStringLiteral("hiddenMaskZ")).toString();
        if (b64.isEmpty() || b64.size() > kMaxHiddenMaskBase64Chars) {
            setErr(errorOut, QStringLiteral("hiddenMaskZ length out of bounds."));
            return false;
        }
        const auto decoded = QByteArray::fromBase64Encoding(
            b64.toLatin1(), QByteArray::Base64Option::AbortOnBase64DecodingErrors);
        if (decoded.decodingStatus != QByteArray::Base64DecodingStatus::Ok || decoded.decoded.size() < 6) {
            setErr(errorOut, QStringLiteral("Corrupt Base64 in scanState.hiddenMaskZ."));
            return false;
        }
        const QByteArray& comp = decoded.decoded;
        const uint32_t expectedLen =
            (static_cast<uint32_t>(static_cast<uint8_t>(comp[0])) << 24U) |
            (static_cast<uint32_t>(static_cast<uint8_t>(comp[1])) << 16U) |
            (static_cast<uint32_t>(static_cast<uint8_t>(comp[2])) << 8U) |
            static_cast<uint32_t>(static_cast<uint8_t>(comp[3]));
        if (expectedLen != static_cast<uint32_t>(maskLen)) {
            setErr(errorOut, QStringLiteral("hiddenMaskZ header length mismatch (zip-bomb guard)."));
            return false;
        }
        const QByteArray raw = qUncompress(comp);
        if (static_cast<std::uint64_t>(raw.size()) != maskLen) {
            setErr(errorOut, QStringLiteral("Failed to decompress scanState.hiddenMaskZ."));
            return false;
        }
        st.hiddenTriangleFlags.resize(static_cast<size_t>(maskLen));
        for (qsizetype i = 0; i < raw.size(); ++i) {
            st.hiddenTriangleFlags[static_cast<size_t>(i)] = (raw[i] != '\0') ? 1U : 0U;
        }
    }

    if (obj.contains(QStringLiteral("liveSection"))) {
        if (!obj.value(QStringLiteral("liveSection")).isObject()) {
            setErr(errorOut, QStringLiteral("scanState.liveSection must be an object."));
            return false;
        }
        const QJsonObject ls = obj.value(QStringLiteral("liveSection")).toObject();
        st.liveSectionActive = ls.value(QStringLiteral("active")).toBool(false);
        st.liveSectionAutoClip = ls.value(QStringLiteral("autoClip")).toBool(false);
        double ox = 0, oy = 0, oz = 0, nx = 0, ny = 0, nz = 1;
        if ((ls.contains(QStringLiteral("origin")) && !jsonToVec3(ls.value(QStringLiteral("origin")), ox, oy, oz)) ||
            (ls.contains(QStringLiteral("normal")) && !jsonToVec3(ls.value(QStringLiteral("normal")), nx, ny, nz))) {
            setErr(errorOut, QStringLiteral("Invalid origin/normal in scanState.liveSection."));
            return false;
        }
        const Eigen::Vector3d nVec(nx, ny, nz);
        if (st.liveSectionActive && nVec.norm() <= 1e-9) {
            setErr(errorOut, QStringLiteral("Degenerate normal in active scanState.liveSection."));
            return false;
        }
        st.liveSectionOrigin = Eigen::Vector3d(ox, oy, oz);
        st.liveSectionNormal = (nVec.norm() > 1e-9) ? nVec.normalized() : Eigen::Vector3d::UnitZ();
    }

    if (obj.contains(QStringLiteral("datumPoints"))) {
        if (!obj.value(QStringLiteral("datumPoints")).isArray()) {
            setErr(errorOut, QStringLiteral("scanState.datumPoints must be an array."));
            return false;
        }
        for (const QJsonValue& pv : obj.value(QStringLiteral("datumPoints")).toArray()) {
            if (!pv.isObject()) { setErr(errorOut, QStringLiteral("Non-object entry in datumPoints.")); return false; }
            const QJsonObject po = pv.toObject();
            double px = 0, py = 0, pz = 0;
            if (!jsonToVec3(po.value(QStringLiteral("position")), px, py, pz)) {
                setErr(errorOut, QStringLiteral("Invalid position in scanState.datumPoints."));
                return false;
            }
            st.datumPoints.push_back({po.value(QStringLiteral("name")).toString(QStringLiteral("DatumPoint")),
                                      Eigen::Vector3d(px, py, pz),
                                      po.value(QStringLiteral("visible")).toBool(true)});
        }
    }

    if (obj.contains(QStringLiteral("datumAxes"))) {
        if (!obj.value(QStringLiteral("datumAxes")).isArray()) {
            setErr(errorOut, QStringLiteral("scanState.datumAxes must be an array."));
            return false;
        }
        for (const QJsonValue& av : obj.value(QStringLiteral("datumAxes")).toArray()) {
            if (!av.isObject()) { setErr(errorOut, QStringLiteral("Non-object entry in datumAxes.")); return false; }
            const QJsonObject ao = av.toObject();
            double x1 = 0, y1 = 0, z1 = 0, x2 = 0, y2 = 0, z2 = 0;
            if (!jsonToVec3(ao.value(QStringLiteral("p1")), x1, y1, z1) ||
                !jsonToVec3(ao.value(QStringLiteral("p2")), x2, y2, z2)) {
                setErr(errorOut, QStringLiteral("Invalid endpoints in scanState.datumAxes."));
                return false;
            }
            const Eigen::Vector3d p1(x1, y1, z1), p2(x2, y2, z2);
            if ((p2 - p1).norm() <= 1e-9) {
                setErr(errorOut, QStringLiteral("Degenerate zero-length axis in scanState.datumAxes."));
                return false;
            }
            st.datumAxes.push_back({ao.value(QStringLiteral("name")).toString(QStringLiteral("DatumAxis")),
                                    p1, p2, ao.value(QStringLiteral("visible")).toBool(true)});
        }
    }

    out = std::move(st);
    return true;
}

} // namespace TubeCAD::Model::detail
