// libs/TubeCAD.TubeCore/src/TubeFrameCodec.cpp
#include <TubeCAD/TubeCore/TubeFrameCodec.h>
#include <TubeCAD/TubeCore/TubeSectionProfileBuilder.h>
#include "TubeNotchHistoryCodec.h"

#include <BRepCheck_Analyzer.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_FormatVersion.hxx>

#include <QByteArray>
#include <QJsonArray>
#include <QJsonValue>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <exception>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>

namespace TubeCAD::TubeCore {

namespace {

constexpr qsizetype kMaxNotchBrepBytes = 32 * 1024 * 1024;
constexpr qsizetype kMaxNotchBrepBase64Chars = 48 * 1024 * 1024;

void setErr(QString* out, const QString& msg) { if (out) *out = msg; }

constexpr std::pair<TubeRole, const char*> kRoleNames[] = {
    {TubeRole::MainHoop, "MainHoop"},
    {TubeRole::APillarHalo, "APillarHalo"},
    {TubeRole::DoorBar, "DoorBar"},
    {TubeRole::CrossBar, "CrossBar"},
    {TubeRole::GussetBrace, "GussetBrace"},
    {TubeRole::Custom, "Custom"},
};

QString roleToString(TubeRole role)
{
    for (const auto& r : kRoleNames) {
        if (r.first == role) return QString::fromLatin1(r.second);
    }
    return QStringLiteral("Custom");
}

bool parseRole(const QString& text, TubeRole& out)
{
    for (const auto& r : kRoleNames) {
        if (text == QLatin1String(r.second)) { out = r.first; return true; }
    }
    return false;
}

QString sectionProfileToString(TubeSectionProfile p)
{
    switch (p) {
    case TubeSectionProfile::SquareShs:      return QStringLiteral("SquareShs");
    case TubeSectionProfile::RectangularRhs: return QStringLiteral("RectangularRhs");
    default:                                 return QStringLiteral("RoundChs");
    }
}

bool parseSectionProfile(const QString& s, TubeSectionProfile& out)
{
    if (s == QLatin1String("RoundChs"))       { out = TubeSectionProfile::RoundChs; return true; }
    if (s == QLatin1String("SquareShs"))      { out = TubeSectionProfile::SquareShs; return true; }
    if (s == QLatin1String("RectangularRhs")) { out = TubeSectionProfile::RectangularRhs; return true; }
    return false;
}

QString alignmentToString(ProfileAlignment a)
{
    switch (a) {
    case ProfileAlignment::TopFlush:    return QStringLiteral("TopFlush");
    case ProfileAlignment::BottomFlush: return QStringLiteral("BottomFlush");
    case ProfileAlignment::LeftFlush:   return QStringLiteral("LeftFlush");
    case ProfileAlignment::RightFlush:  return QStringLiteral("RightFlush");
    default:                            return QStringLiteral("Center");
    }
}

bool parseAlignment(const QString& s, ProfileAlignment& out)
{
    if (s == QLatin1String("Center"))      { out = ProfileAlignment::Center; return true; }
    if (s == QLatin1String("TopFlush"))    { out = ProfileAlignment::TopFlush; return true; }
    if (s == QLatin1String("BottomFlush")) { out = ProfileAlignment::BottomFlush; return true; }
    if (s == QLatin1String("LeftFlush"))   { out = ProfileAlignment::LeftFlush; return true; }
    if (s == QLatin1String("RightFlush"))  { out = ProfileAlignment::RightFlush; return true; }
    return false;
}

QJsonArray vec3ToJson(const Eigen::Vector3d& v) { return QJsonArray{v.x(), v.y(), v.z()}; }

bool jsonToVec3(const QJsonValue& val, Eigen::Vector3d& out)
{
    if (!val.isArray()) return false;
    const QJsonArray a = val.toArray();
    if (a.size() != 3 || !a[0].isDouble() || !a[1].isDouble() || !a[2].isDouble()) return false;
    out = Eigen::Vector3d(a[0].toDouble(), a[1].toDouble(), a[2].toDouble());
    return out.allFinite();
}

bool readFiniteNumber(const QJsonObject& obj, const QString& key, double& out,
                      bool required, double defaultVal, QString* errorOut)
{
    if (!obj.contains(key)) {
        if (required) { setErr(errorOut, QStringLiteral("Missing required field '%1' in tubeFrame.").arg(key)); return false; }
        out = defaultVal;
        return true;
    }
    const QJsonValue v = obj.value(key);
    if (!v.isDouble() || !std::isfinite(v.toDouble())) {
        setErr(errorOut, QStringLiteral("Field '%1' in tubeFrame must be finite.").arg(key));
        return false;
    }
    out = v.toDouble();
    return true;
}

bool readPositiveInt(const QJsonObject& obj, const QString& key, int& out, QString* errorOut)
{
    const QJsonValue v = obj.value(key);
    if (!v.isDouble()) { setErr(errorOut, QStringLiteral("Field '%1' in tubeFrame must be an integer.").arg(key)); return false; }
    const double d = v.toDouble();
    if (!std::isfinite(d) || std::trunc(d) != d || d < 1.0 || d >= static_cast<double>(INT_MAX)) {
        setErr(errorOut, QStringLiteral("Field '%1' in tubeFrame must be a positive ID.").arg(key));
        return false;
    }
    out = static_cast<int>(d);
    return true;
}

bool encodeNotchedShape(const TopoDS_Shape& shape, QString& outBase64)
{
    outBase64.clear();
    if (shape.IsNull()) return false;
    try {
        std::ostringstream oss(std::ios::binary);
        BRepTools::Write(shape, oss, Standard_False, Standard_False, TopTools_FormatVersion_CURRENT);
        const std::string brep = oss.str();
        if (brep.empty() || brep.size() > static_cast<size_t>(kMaxNotchBrepBytes)) return false;
        const QByteArray compressed = qCompress(
            QByteArray::fromRawData(brep.data(), static_cast<qsizetype>(brep.size())), 6);
        if (compressed.isEmpty()) return false;
        const QByteArray b64 = compressed.toBase64();
        if (b64.size() > kMaxNotchBrepBase64Chars) return false;
        outBase64 = QString::fromLatin1(b64);
        return true;
    } catch (const Standard_Failure&) {
        return false;
    } catch (const std::exception&) {
        return false;
    }
}

bool decodeNotchedShape(const QJsonValue& value, int memberId, TopoDS_Shape& outShape, QString* errorOut)
{
    if (!value.isString()) {
        setErr(errorOut, QStringLiteral("notchedBrepZ must be a string on tube member %1.").arg(memberId));
        return false;
    }
    const QString b64 = value.toString();
    if (b64.isEmpty() || b64.size() > kMaxNotchBrepBase64Chars) {
        setErr(errorOut, QStringLiteral("notchedBrepZ length out of bounds on tube member %1.").arg(memberId));
        return false;
    }
    const auto decoded = QByteArray::fromBase64Encoding(
        b64.toLatin1(), QByteArray::Base64Option::AbortOnBase64DecodingErrors);
    if (decoded.decodingStatus != QByteArray::Base64DecodingStatus::Ok || decoded.decoded.size() < 6) {
        setErr(errorOut, QStringLiteral("Invalid Base64 in notchedBrepZ on tube member %1.").arg(memberId));
        return false;
    }
    const QByteArray& comp = decoded.decoded;
    if (comp.size() > kMaxNotchBrepBytes + 1024) {
        setErr(errorOut, QStringLiteral("Oversized compressed notchedBrepZ on tube member %1.").arg(memberId));
        return false;
    }
    const uint32_t expectedLen =
        (static_cast<uint32_t>(static_cast<uint8_t>(comp[0])) << 24U) |
        (static_cast<uint32_t>(static_cast<uint8_t>(comp[1])) << 16U) |
        (static_cast<uint32_t>(static_cast<uint8_t>(comp[2])) << 8U) |
        static_cast<uint32_t>(static_cast<uint8_t>(comp[3]));
    if (expectedLen == 0U || expectedLen > static_cast<uint32_t>(kMaxNotchBrepBytes)) {
        setErr(errorOut, QStringLiteral("notchedBrepZ uncompressed length (%1) exceeds limit on tube member %2.")
            .arg(expectedLen).arg(memberId));
        return false;
    }
    const QByteArray raw = qUncompress(comp);
    if (raw.isEmpty() || raw.size() > kMaxNotchBrepBytes ||
        static_cast<uint32_t>(raw.size()) != expectedLen) {
        setErr(errorOut, QStringLiteral("Failed or header-mismatched notchedBrepZ decompression on tube member %1.").arg(memberId));
        return false;
    }
    try {
        std::istringstream iss(std::string(raw.constData(), static_cast<size_t>(raw.size())), std::ios::binary);
        TopoDS_Shape shape;
        BRep_Builder builder;
        BRepTools::Read(shape, iss, builder);
        if (shape.IsNull() || !TopExp_Explorer(shape, TopAbs_SOLID).More()) {
            setErr(errorOut, QStringLiteral("notchedBrepZ contains no valid solid on tube member %1.").arg(memberId));
            return false;
        }
        if (BRepCheck_Analyzer(shape).IsValid() != Standard_True) {
            setErr(errorOut, QStringLiteral("notchedBrepZ failed B-Rep validity check on tube member %1.").arg(memberId));
            return false;
        }
        outShape = shape;
        return true;
    } catch (const Standard_Failure& ex) {
        setErr(errorOut, QStringLiteral("OCCT notchedBrepZ decode error on tube member %1: %2")
            .arg(memberId).arg(QString::fromLatin1(ex.GetMessageString())));
        return false;
    } catch (const std::exception& ex) {
        setErr(errorOut, QStringLiteral("notchedBrepZ decode error on tube member %1: %2")
            .arg(memberId).arg(QString::fromUtf8(ex.what())));
        return false;
    }
}

} // namespace

QJsonObject TubeFrameCodec::serializeAssembly(
    const TubeFrameAssembly& assembly,
    const std::vector<int>& hiddenMemberIds)
{
    if (assembly.members().empty()) {
        return QJsonObject{};
    }

    QJsonArray membersArr;
    for (const auto& m : assembly.members()) {
        QJsonObject mo;
        mo[QStringLiteral("id")] = m.id;
        mo[QStringLiteral("name")] = m.name();
        mo[QStringLiteral("role")] = roleToString(m.role());
        mo[QStringLiteral("outerDiameterMm")] = m.outerDiameterMm();
        mo[QStringLiteral("wallThicknessMm")] = m.wallThicknessMm();

        if (m.kind == TubeMemberKind::BentTube) {
            mo[QStringLiteral("kind")] = QStringLiteral("BentTube");
            mo[QStringLiteral("dieId")] = m.bentSpec.dieId;
            mo[QStringLiteral("clrMm")] = m.bentSpec.clrMm;
            mo[QStringLiteral("minClampLengthMm")] = m.bentSpec.minClampLengthMm;
            mo[QStringLiteral("maxBendAngleDeg")] = m.bentSpec.maxBendAngleDeg;
            QJsonArray pts;
            for (const auto& p : m.bentSpec.piPoints) pts.append(vec3ToJson(p));
            mo[QStringLiteral("piPoints")] = pts;
        } else {
            // DEC-SC-004: CutWeldMember strictly carries start/end without bend/CLR/YBC fields.
            mo[QStringLiteral("kind")] = QStringLiteral("CutWeldMember");
            mo[QStringLiteral("startPoint")] = vec3ToJson(m.cutWeldSpec.startPoint);
            mo[QStringLiteral("endPoint")] = vec3ToJson(m.cutWeldSpec.endPoint);
            if (m.cutWeldSpec.sectionProfile != TubeSectionProfile::RoundChs ||
                m.cutWeldSpec.alignment != ProfileAlignment::Center ||
                std::abs(m.cutWeldSpec.rotationDeg) > 1e-6) {
                const double w = TubeSectionProfileBuilder::effectiveWidthMm(m.cutWeldSpec);
                const double h = TubeSectionProfileBuilder::effectiveHeightMm(m.cutWeldSpec);
                mo[QStringLiteral("outerDiameterMm")] = std::min(w, h); // F2 invariant
                mo[QStringLiteral("sectionProfile")] = sectionProfileToString(m.cutWeldSpec.sectionProfile);
                mo[QStringLiteral("sectionWidthMm")] = w;
                mo[QStringLiteral("sectionHeightMm")] = h;
                mo[QStringLiteral("cornerRadiusMm")] = m.cutWeldSpec.cornerRadiusMm;
                mo[QStringLiteral("alignment")] = alignmentToString(m.cutWeldSpec.alignment);
                mo[QStringLiteral("rotationDeg")] = m.cutWeldSpec.rotationDeg;
                mo[QStringLiteral("refUpHint")] = vec3ToJson(m.cutWeldSpec.refUpHint);
            }
        }

        if (m.hasNotch && !m.notchedShape.IsNull()) {
            QString b64;
            if (encodeNotchedShape(m.notchedShape, b64)) {
                mo[QStringLiteral("hasNotch")] = true;
                mo[QStringLiteral("notchedBrepZ")] = b64;
            }
        }
        membersArr.append(mo);
    }

    QJsonObject root{
        {QStringLiteral("schemaVersion"), kSchemaVersion},
        {QStringLiteral("members"), membersArr}
    };
    if (!hiddenMemberIds.empty()) {
        std::vector<int> sorted = hiddenMemberIds;
        std::sort(sorted.begin(), sorted.end());
        QJsonArray hid;
        for (int id : sorted) hid.append(id);
        root[QStringLiteral("hiddenMemberIds")] = hid;
    }
    detail::serializeNotchHistory(assembly, root);
    return root;
}

bool TubeFrameCodec::deserializeAssembly(
    const QJsonObject& obj,
    TubeFrameAssembly& outAssembly,
    std::vector<int>* outHiddenMemberIds,
    QString* errorOut)
{
    if (errorOut) errorOut->clear();
    if (obj.isEmpty()) {
        outAssembly.clear();
        if (outHiddenMemberIds) outHiddenMemberIds->clear();
        return true;
    }

    if (obj.contains(QStringLiteral("schemaVersion"))) {
        int ver = -1;
        if (!readPositiveInt(obj, QStringLiteral("schemaVersion"), ver, errorOut) || ver != kSchemaVersion) {
            setErr(errorOut, QStringLiteral("Unsupported tubeFrame.schemaVersion (expected %1).").arg(kSchemaVersion));
            return false;
        }
    }
    if (!obj.value(QStringLiteral("members")).isArray()) {
        setErr(errorOut, QStringLiteral("tubeFrame.members must be a JSON array."));
        return false;
    }

    TubeFrameAssembly staged;
    std::unordered_set<int> seenIds;
    std::vector<std::pair<int, QJsonValue>> pendingNotches;

    for (const QJsonValue& mv : obj.value(QStringLiteral("members")).toArray()) {
        if (!mv.isObject()) {
            setErr(errorOut, QStringLiteral("Non-object member in tubeFrame.members."));
            return false;
        }
        const QJsonObject mo = mv.toObject();
        int mid = -1;
        if (!readPositiveInt(mo, QStringLiteral("id"), mid, errorOut) || !seenIds.insert(mid).second) {
            setErr(errorOut, QStringLiteral("Invalid or duplicate member ID in tubeFrame.members."));
            return false;
        }
        TubeRole role = TubeRole::Custom;
        if (mo.contains(QStringLiteral("role")) && !parseRole(mo.value(QStringLiteral("role")).toString(), role)) {
            setErr(errorOut, QStringLiteral("Invalid TubeRole on tube member %1.").arg(mid));
            return false;
        }
        double od = 48.3, wt = 3.0;
        if (!readFiniteNumber(mo, QStringLiteral("outerDiameterMm"), od, true, 48.3, errorOut) ||
            !readFiniteNumber(mo, QStringLiteral("wallThicknessMm"), wt, true, 3.0, errorOut) ||
            wt <= 0.1) {
            setErr(errorOut, QStringLiteral("Invalid OD/wallThickness on tube member %1.").arg(mid));
            return false;
        }
        const bool hasBoxProfile = mo.contains(QStringLiteral("sectionProfile")) &&
            mo.value(QStringLiteral("sectionProfile")).toString() != QLatin1String("RoundChs");
        if (!hasBoxProfile && (od <= 1.0 || 2.0 * wt >= od)) {
            setErr(errorOut, QStringLiteral("Invalid OD/wallThickness on tube member %1.").arg(mid));
            return false;
        }

        const QString kind = mo.value(QStringLiteral("kind")).toString();
        const QString name = mo.value(QStringLiteral("name")).toString();
        QString buildErr;

        if (kind == QLatin1String("BentTube")) {
            BentTubeSpec spec;
            spec.id = mid;
            spec.name = name;
            spec.role = role;
            spec.dieId = mo.value(QStringLiteral("dieId")).toString();
            spec.outerDiameterMm = od;
            spec.wallThicknessMm = wt;
            if (!readFiniteNumber(mo, QStringLiteral("clrMm"), spec.clrMm, true, 145.0, errorOut) ||
                !readFiniteNumber(mo, QStringLiteral("minClampLengthMm"), spec.minClampLengthMm, false, 75.0, errorOut) ||
                !readFiniteNumber(mo, QStringLiteral("maxBendAngleDeg"), spec.maxBendAngleDeg, false, 180.0, errorOut) ||
                !mo.value(QStringLiteral("piPoints")).isArray()) {
                setErr(errorOut, QStringLiteral("Invalid BentTube parameters on member %1.").arg(mid));
                return false;
            }
            const QJsonArray pts = mo.value(QStringLiteral("piPoints")).toArray();
            if (pts.size() < 2) {
                setErr(errorOut, QStringLiteral("BentTube %1 requires >= 2 PI points.").arg(mid));
                return false;
            }
            for (const QJsonValue& pv : pts) {
                Eigen::Vector3d p;
                if (!jsonToVec3(pv, p)) {
                    setErr(errorOut, QStringLiteral("Invalid PI point on BentTube %1.").arg(mid));
                    return false;
                }
                spec.piPoints.push_back(p);
            }
            if (staged.addBentTube(spec, &buildErr) != mid) {
                setErr(errorOut, QStringLiteral("Failed to rebuild BentTube %1: %2").arg(mid).arg(buildErr));
                return false;
            }
        } else if (kind == QLatin1String("CutWeldMember")) {
            if (mo.contains(QStringLiteral("clrMm")) || mo.contains(QStringLiteral("piPoints"))) {
                setErr(errorOut, QStringLiteral("DEC-SC-004 violation: CutWeldMember %1 cannot contain bend/CLR fields.").arg(mid));
                return false;
            }
            CutWeldMemberSpec spec;
            spec.id = mid;
            spec.name = name;
            spec.role = role;
            spec.outerDiameterMm = od;
            spec.wallThicknessMm = wt;
            if (!jsonToVec3(mo.value(QStringLiteral("startPoint")), spec.startPoint) ||
                !jsonToVec3(mo.value(QStringLiteral("endPoint")), spec.endPoint)) {
                setErr(errorOut, QStringLiteral("Invalid startPoint/endPoint on CutWeldMember %1.").arg(mid));
                return false;
            }
            if (mo.contains(QStringLiteral("sectionProfile"))) {
                if (!parseSectionProfile(mo.value(QStringLiteral("sectionProfile")).toString(), spec.sectionProfile)) {
                    setErr(errorOut, QStringLiteral("Invalid sectionProfile on CutWeldMember %1.").arg(mid));
                    return false;
                }
            }
            if (mo.contains(QStringLiteral("sectionWidthMm")) &&
                !readFiniteNumber(mo, QStringLiteral("sectionWidthMm"), spec.sectionWidthMm, false, od, errorOut)) return false;
            if (mo.contains(QStringLiteral("sectionHeightMm")) &&
                !readFiniteNumber(mo, QStringLiteral("sectionHeightMm"), spec.sectionHeightMm, false, spec.sectionWidthMm, errorOut)) return false;
            if (mo.contains(QStringLiteral("cornerRadiusMm")) &&
                !readFiniteNumber(mo, QStringLiteral("cornerRadiusMm"), spec.cornerRadiusMm, false, 0.0, errorOut)) return false;
            if (mo.contains(QStringLiteral("alignment")) &&
                !parseAlignment(mo.value(QStringLiteral("alignment")).toString(), spec.alignment)) {
                setErr(errorOut, QStringLiteral("Invalid alignment on CutWeldMember %1.").arg(mid));
                return false;
            }
            if (mo.contains(QStringLiteral("rotationDeg")) &&
                !readFiniteNumber(mo, QStringLiteral("rotationDeg"), spec.rotationDeg, false, 0.0, errorOut)) return false;
            if (mo.contains(QStringLiteral("refUpHint")) &&
                !jsonToVec3(mo.value(QStringLiteral("refUpHint")), spec.refUpHint)) {
                setErr(errorOut, QStringLiteral("Invalid refUpHint on CutWeldMember %1.").arg(mid));
                return false;
            }
            if (spec.sectionProfile != TubeSectionProfile::RoundChs) {
                const double w = TubeSectionProfileBuilder::effectiveWidthMm(spec);
                const double h = TubeSectionProfileBuilder::effectiveHeightMm(spec);
                spec.outerDiameterMm = std::min(w, h);
                if (w < 4.0 || h < 4.0 || 2.0 * spec.wallThicknessMm >= std::min(w, h)) {
                    setErr(errorOut, QStringLiteral("Invalid SHS/RHS dimensions on CutWeldMember %1.").arg(mid));
                    return false;
                }
            }
            if (staged.addCutWeldMember(spec, &buildErr) != mid) {
                setErr(errorOut, QStringLiteral("Failed to rebuild CutWeldMember %1: %2").arg(mid).arg(buildErr));
                return false;
            }
        } else {
            setErr(errorOut, QStringLiteral("Unknown tube member kind '%1' on member %2.").arg(kind).arg(mid));
            return false;
        }

        if (mo.value(QStringLiteral("hasNotch")).toBool(false) || mo.contains(QStringLiteral("notchedBrepZ"))) {
            pendingNotches.emplace_back(mid, mo.value(QStringLiteral("notchedBrepZ")));
        }
    }

    // Pass 2: Decode notched B-Reps after all members exist so TubeFeatureHistory can recover exact header provenance.
    for (const auto& [mid, brepVal] : pendingNotches) {
        TopoDS_Shape notched;
        if (!decodeNotchedShape(brepVal, mid, notched, errorOut) ||
            !staged.setNotchedShape(mid, notched)) {
            return false;
        }
    }

    std::vector<int> hiddenIds;
    if (obj.contains(QStringLiteral("hiddenMemberIds"))) {
        if (!obj.value(QStringLiteral("hiddenMemberIds")).isArray()) {
            setErr(errorOut, QStringLiteral("tubeFrame.hiddenMemberIds must be an array."));
            return false;
        }
        for (const QJsonValue& hv : obj.value(QStringLiteral("hiddenMemberIds")).toArray()) {
            const double hd = hv.toDouble(-1.0);
            if (!hv.isDouble() || !std::isfinite(hd) || std::trunc(hd) != hd ||
                hd < 1.0 || hd >= static_cast<double>(INT_MAX)) {
                setErr(errorOut, QStringLiteral("Invalid integer in tubeFrame.hiddenMemberIds."));
                return false;
            }
            hiddenIds.push_back(static_cast<int>(hd));
        }
    }

    if (!detail::deserializeNotchHistory(obj, staged, errorOut)) {
        return false;
    }

    outAssembly = std::move(staged);
    if (outHiddenMemberIds) *outHiddenMemberIds = std::move(hiddenIds);
    return true;
}

} // namespace TubeCAD::TubeCore
