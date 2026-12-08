// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2Codec.cpp
// Core primitive, Plane, TopoRef & BodyStatus JSON codecs (Sketch codec lives in ProjectSerializerV2SketchCodec.cpp).
#include "ProjectSerializerV2Codec.h"

#include <climits>
#include <cmath>
#include <utility>

namespace TubeCAD::Model::detail {

namespace {

void setErr(QString* out, const QString& msg) { if (out) *out = msg; }

template <typename Enum, size_t N>
QString lookupEnumName(Enum value, const std::pair<Enum, const char*> (&table)[N], const char* fallback)
{
    for (const auto& entry : table) {
        if (entry.first == value) return QString::fromLatin1(entry.second);
    }
    return QString::fromLatin1(fallback);
}

template <typename Enum, size_t N>
bool parseEnumName(const QString& text, const std::pair<Enum, const char*> (&table)[N], Enum& out)
{
    for (const auto& entry : table) {
        if (text == QLatin1String(entry.second)) {
            out = entry.first;
            return true;
        }
    }
    return false;
}

constexpr std::pair<TopoRole, const char*> kTopoRoleNames[] = {
    {TopoRole::TopCap, "TopCap"},                         {TopoRole::BottomCap, "BottomCap"},
    {TopoRole::SideWall, "SideWall"},                     {TopoRole::FilletFace, "FilletFace"},
    {TopoRole::ChamferFace, "ChamferFace"},               {TopoRole::RevolveFace, "RevolveFace"},
    {TopoRole::StlTrimmedCap, "StlTrimmedCap"},           {TopoRole::OffsetFace, "OffsetFace"},
    {TopoRole::ShellInnerWall, "ShellInnerWall"},         {TopoRole::HoleCylindricalWall, "HoleCylindricalWall"},
    {TopoRole::SplitCap, "SplitCap"}, {TopoRole::TubeOuterWall, "TubeOuterWall"}, {TopoRole::TubeInnerWall, "TubeInnerWall"},
    {TopoRole::TubeStartCap, "TubeStartCap"}, {TopoRole::TubeEndCap, "TubeEndCap"}, {TopoRole::TubeNotchCut, "TubeNotchCut"},
    {TopoRole::TubeBendOuter, "TubeBendOuter"}, {TopoRole::TubeBendInner, "TubeBendInner"},
    {TopoRole::GenericFace, "GenericFace"}, {TopoRole::GenericEdge, "GenericEdge"},
    {TopoRole::SubDOuterSkin, "SubDOuterSkin"}, {TopoRole::SubDInnerSkin, "SubDInnerSkin"},
    {TopoRole::SubDRim, "SubDRim"}, {TopoRole::SubDFlatPad, "SubDFlatPad"},
    {TopoRole::SubDFlange, "SubDFlange"}, {TopoRole::SubDPanelSeamWall, "SubDPanelSeamWall"},
};

} // namespace

bool readFiniteDouble(const QJsonObject& obj, const QString& key, double& out,
                      bool required, double defaultVal, QString* errorOut)
{
    if (!obj.contains(key)) {
        if (required) {
            setErr(errorOut, QStringLiteral("Missing required numeric field '%1'.").arg(key));
            return false;
        }
        out = defaultVal;
        return true;
    }
    const QJsonValue v = obj.value(key);
    if (!v.isDouble()) {
        setErr(errorOut, QStringLiteral("Field '%1' must be a finite number.").arg(key));
        return false;
    }
    const double d = v.toDouble();
    if (!std::isfinite(d)) {
        setErr(errorOut, QStringLiteral("Field '%1' must be finite.").arg(key));
        return false;
    }
    out = d;
    return true;
}

bool readStrictInt(const QJsonObject& obj, const QString& key, int& out,
                   bool required, int defaultVal, QString* errorOut)
{
    if (!obj.contains(key)) {
        if (required) {
            setErr(errorOut, QStringLiteral("Missing required integer field '%1'.").arg(key));
            return false;
        }
        out = defaultVal;
        return true;
    }
    const QJsonValue v = obj.value(key);
    if (!v.isDouble()) {
        setErr(errorOut, QStringLiteral("Field '%1' must be an integer.").arg(key));
        return false;
    }
    const double d = v.toDouble();
    if (!std::isfinite(d) || std::trunc(d) != d ||
        d < static_cast<double>(INT_MIN) || d > static_cast<double>(INT_MAX)) {
        setErr(errorOut, QStringLiteral("Field '%1' is out of integer range.").arg(key));
        return false;
    }
    out = static_cast<int>(d);
    return true;
}

bool isValidPositiveId(int id)
{
    return id > 0 && id < INT_MAX;
}

QJsonArray vec3ToJson(double x, double y, double z)
{
    return QJsonArray{x, y, z};
}

bool jsonToVec3(const QJsonValue& val, double& x, double& y, double& z)
{
    if (!val.isArray()) return false;
    const QJsonArray arr = val.toArray();
    if (arr.size() != 3 || !arr[0].isDouble() || !arr[1].isDouble() || !arr[2].isDouble()) return false;
    x = arr[0].toDouble();
    y = arr[1].toDouble();
    z = arr[2].toDouble();
    return std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
}

QJsonObject planeToJson(const Geometry::Plane& plane)
{
    const auto o = plane.origin();
    const auto n = plane.normal();
    const auto x = plane.xAxis();
    return QJsonObject{
        {QStringLiteral("origin"), vec3ToJson(o.x(), o.y(), o.z())},
        {QStringLiteral("normal"), vec3ToJson(n.x(), n.y(), n.z())},
        {QStringLiteral("xAxis"), vec3ToJson(x.x(), x.y(), x.z())}
    };
}

bool jsonToPlane(const QJsonObject& obj, Geometry::Plane& out)
{
    double ox = 0, oy = 0, oz = 0, nx = 0, ny = 0, nz = 0;
    if (!jsonToVec3(obj.value(QStringLiteral("origin")), ox, oy, oz)) return false;
    if (!jsonToVec3(obj.value(QStringLiteral("normal")), nx, ny, nz)) return false;
    const Geometry::Vector3 nVec(nx, ny, nz);
    const double nLen = nVec.length();
    if (!std::isfinite(nLen) || nLen <= 1e-12) return false;

    if (obj.contains(QStringLiteral("xAxis"))) {
        double xx = 0, xy = 0, xz = 0;
        if (!jsonToVec3(obj.value(QStringLiteral("xAxis")), xx, xy, xz)) return false;
        const Geometry::Vector3 xVec(xx, xy, xz);
        const double xLen = xVec.length();
        if (!std::isfinite(xLen) || xLen <= 1e-12) return false;
        out = Geometry::Plane(Geometry::Point3(ox, oy, oz), nVec, xVec);
    } else {
        out = Geometry::Plane(Geometry::Point3(ox, oy, oz), nVec);
    }
    return true;
}

QString topoRoleToString(TopoRole role)
{
    return lookupEnumName(role, kTopoRoleNames, "GenericFace");
}

bool parseTopoRole(const QString& text, TopoRole& out)
{
    return parseEnumName(text, kTopoRoleNames, out);
}

QString bodyStatusToString(BodyStatus status)
{
    switch (status) {
        case BodyStatus::Active:     return QStringLiteral("Active");
        case BodyStatus::Consumed:   return QStringLiteral("Consumed");
        case BodyStatus::Suppressed: return QStringLiteral("Suppressed");
    }
    return QStringLiteral("Active");
}

bool isKnownFeatureType(const QString& t)
{
    return t == QLatin1String("ExtrudeFeature")       || t == QLatin1String("CutExtrudeFeature") ||
           t == QLatin1String("RevolveFeature")       || t == QLatin1String("CutRevolveFeature") ||
           t == QLatin1String("FilletFeature")        || t == QLatin1String("ChamferFeature") ||
           t == QLatin1String("TubeFeature")          || t == QLatin1String("BooleanFeature") ||
           t == QLatin1String("SweepFeature")         || t == QLatin1String("LoftFeature") ||
           t == QLatin1String("HoleWizardFeature")    || t == QLatin1String("OffsetFaceFeature") ||
           t == QLatin1String("ShellFeature")         || t == QLatin1String("SplitBodyFeature") ||
           t == QLatin1String("Pattern3DFeature")      || t == QLatin1String("ImportedBodyFeature") ||
           t == QLatin1String("TransformBodyFeature")  || t == QLatin1String("RibFeature") ||
           t == QLatin1String("ReferencePlaneFeature") || t == QLatin1String("ReferenceAxisFeature") ||
           t == QLatin1String("ReferencePointFeature") || t == QLatin1String("SubDSurfaceFeature") ||
           t == QLatin1String("SurfaceTrimFeature")    || t == QLatin1String("SplitPanelsFeature") ||
           t == QLatin1String("SubD3DCurveFeature");
}

} // namespace TubeCAD::Model::detail
