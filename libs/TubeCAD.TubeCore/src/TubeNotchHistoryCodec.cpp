// libs/TubeCAD.TubeCore/src/TubeNotchHistoryCodec.cpp
// Stage B-4 (B4-05 / D4): Optional JSON serialization for notchJoints & slotCuts preserving .tcproj v2/v3 compatibility.
#include "TubeNotchHistoryCodec.h"

#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <Standard_Failure.hxx>
#include <TopTools_FormatVersion.hxx>

#include <QByteArray>
#include <QJsonArray>
#include <QJsonValue>

#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>

namespace TubeCAD::TubeCore::detail {

namespace {

constexpr qsizetype kMaxSlotBrepBytes = 16 * 1024 * 1024;

QString modeToStr(NotchJointMode m)
{
    switch (m) {
    case NotchJointMode::CopeLaserOd: return QStringLiteral("CopeLaserOd");
    case NotchJointMode::Miter:       return QStringLiteral("Miter");
    default:                          return QStringLiteral("CopeLaserId");
    }
}

bool parseMode(const QString& s, NotchJointMode& out)
{
    if (s == QLatin1String("CopeLaserId")) { out = NotchJointMode::CopeLaserId; return true; }
    if (s == QLatin1String("CopeLaserOd")) { out = NotchJointMode::CopeLaserOd; return true; }
    if (s == QLatin1String("Miter"))       { out = NotchJointMode::Miter; return true; }
    return false;
}

QString encodeShapeB64(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return QString();
    try {
        std::ostringstream oss(std::ios::binary);
        BRepTools::Write(shape, oss, Standard_False, Standard_False, TopTools_FormatVersion_CURRENT);
        const std::string brep = oss.str();
        if (brep.empty() || brep.size() > static_cast<size_t>(kMaxSlotBrepBytes)) return QString();
        const QByteArray comp = qCompress(QByteArray::fromRawData(brep.data(), static_cast<qsizetype>(brep.size())), 6);
        return comp.isEmpty() ? QString() : QString::fromLatin1(comp.toBase64());
    } catch (const Standard_Failure&) { return QString(); }
}

bool decodeShapeB64(const QString& b64, TopoDS_Shape& outShape)
{
    if (b64.isEmpty()) return false;
    const auto dec = QByteArray::fromBase64Encoding(b64.toLatin1(), QByteArray::Base64Option::AbortOnBase64DecodingErrors);
    if (dec.decodingStatus != QByteArray::Base64DecodingStatus::Ok || dec.decoded.size() < 6) return false;
    const QByteArray raw = qUncompress(dec.decoded);
    if (raw.isEmpty() || raw.size() > kMaxSlotBrepBytes) return false;
    try {
        std::istringstream iss(std::string(raw.constData(), static_cast<size_t>(raw.size())), std::ios::binary);
        TopoDS_Shape shape;
        BRep_Builder builder;
        BRepTools::Read(shape, iss, builder);
        if (shape.IsNull()) return false;
        outShape = shape;
        return true;
    } catch (const Standard_Failure&) { return false; }
}

} // namespace

void serializeNotchHistory(const TubeFrameAssembly& assembly, QJsonObject& root)
{
    if (!assembly.notchJoints().empty()) {
        QJsonArray arr;
        for (const auto& j : assembly.notchJoints()) {
            QJsonObject jo;
            jo[QStringLiteral("jointId")] = j.jointId;
            jo[QStringLiteral("branchMemberId")] = j.branchMemberId;
            jo[QStringLiteral("headerMemberId")] = j.headerMemberId;
            jo[QStringLiteral("mode")] = modeToStr(j.mode);
            jo[QStringLiteral("weldGapMm")] = j.weldGapMm;
            jo[QStringLiteral("flipSide")] = j.flipSide;
            jo[QStringLiteral("valid")] = j.valid;
            if (!j.diagnostic.isEmpty()) jo[QStringLiteral("diagnostic")] = j.diagnostic;
            jo[QStringLiteral("junctionPointWorld")] = QJsonArray{
                j.junctionPointWorld.x(), j.junctionPointWorld.y(), j.junctionPointWorld.z()};
            arr.append(jo);
        }
        root[QStringLiteral("notchJoints")] = arr;
    }

    if (!assembly.slotCuts().empty()) {
        QJsonArray arr;
        for (const auto& sc : assembly.slotCuts()) {
            const QString b64 = encodeShapeB64(sc.slotToolShape);
            if (b64.isEmpty()) continue;
            QJsonObject so;
            so[QStringLiteral("slotCutId")] = sc.slotCutId;
            so[QStringLiteral("targetMemberId")] = sc.targetMemberId;
            so[QStringLiteral("label")] = sc.label;
            so[QStringLiteral("valid")] = sc.valid;
            so[QStringLiteral("slotToolBrepZ")] = b64;
            arr.append(so);
        }
        if (!arr.isEmpty()) root[QStringLiteral("slotCuts")] = arr;
    }
}

bool deserializeNotchHistory(const QJsonObject& root, TubeFrameAssembly& staged, QString* errorOut)
{
    if (root.contains(QStringLiteral("notchJoints"))) {
        if (!root.value(QStringLiteral("notchJoints")).isArray()) {
            if (errorOut) *errorOut = QStringLiteral("tubeFrame.notchJoints must be an array.");
            return false;
        }
        std::vector<NotchJointSpec> joints;
        for (const QJsonValue& jv : root.value(QStringLiteral("notchJoints")).toArray()) {
            if (!jv.isObject()) continue;
            const QJsonObject jo = jv.toObject();
            NotchJointSpec j;
            j.jointId = jo.value(QStringLiteral("jointId")).toInt(0);
            j.branchMemberId = jo.value(QStringLiteral("branchMemberId")).toInt(-1);
            j.headerMemberId = jo.value(QStringLiteral("headerMemberId")).toInt(-1);
            if (!parseMode(jo.value(QStringLiteral("mode")).toString(), j.mode)) {
                j.mode = NotchJointMode::CopeLaserId;
            }
            const double gap = jo.value(QStringLiteral("weldGapMm")).toDouble(0.0);
            j.weldGapMm = (std::isfinite(gap) && gap >= 0.0) ? gap : 0.0;
            j.flipSide = jo.value(QStringLiteral("flipSide")).toBool(false);
            j.valid = jo.value(QStringLiteral("valid")).toBool(true);
            j.diagnostic = jo.value(QStringLiteral("diagnostic")).toString();
            const QJsonArray jp = jo.value(QStringLiteral("junctionPointWorld")).toArray();
            if (jp.size() == 3) {
                j.junctionPointWorld = Eigen::Vector3d(jp[0].toDouble(), jp[1].toDouble(), jp[2].toDouble());
            }
            if (j.branchMemberId > 0 && j.headerMemberId > 0) joints.push_back(std::move(j));
        }
        staged.setNotchJoints(std::move(joints));
    }

    if (root.contains(QStringLiteral("slotCuts"))) {
        if (!root.value(QStringLiteral("slotCuts")).isArray()) {
            if (errorOut) *errorOut = QStringLiteral("tubeFrame.slotCuts must be an array.");
            return false;
        }
        std::vector<TubeSlotCutSpec> cuts;
        for (const QJsonValue& sv : root.value(QStringLiteral("slotCuts")).toArray()) {
            if (!sv.isObject()) continue;
            const QJsonObject so = sv.toObject();
            TubeSlotCutSpec sc;
            sc.slotCutId = so.value(QStringLiteral("slotCutId")).toInt(0);
            sc.targetMemberId = so.value(QStringLiteral("targetMemberId")).toInt(-1);
            sc.label = so.value(QStringLiteral("label")).toString();
            sc.valid = so.value(QStringLiteral("valid")).toBool(true);
            if (sc.targetMemberId > 0 && decodeShapeB64(so.value(QStringLiteral("slotToolBrepZ")).toString(), sc.slotToolShape)) {
                cuts.push_back(std::move(sc));
            }
        }
        staged.setSlotCuts(std::move(cuts));
    }
    return true;
}

} // namespace TubeCAD::TubeCore::detail
