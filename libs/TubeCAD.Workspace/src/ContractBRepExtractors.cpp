// libs/TubeCAD.Workspace/src/ContractBRepExtractors.cpp
// Internal Layer 2 OCCT B-Rep inward bore & planar mount extractors + Contract JSON codecs (ZERO VTK/QtGui).
#include "ContractBRepExtractors.h"

#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <BRepLProp_SLProps.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>

#include <QFile>
#include <QJsonDocument>
#include <QJsonParseError>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Workspace {

namespace detail {

namespace {
constexpr double kPi = 3.14159265358979323846;
} // namespace

QJsonArray contractVec3Json(const Eigen::Vector3d& v)
{
    return QJsonArray{
        std::round(v.x() * 1e4) / 1e4,
        std::round(v.y() * 1e4) / 1e4,
        std::round(v.z() * 1e4) / 1e4
    };
}

QString normalizeContractId(const QString& s)
{
    QString out;
    out.reserve(s.size());
    for (QChar ch : s.toLower()) {
        if (ch.isLetterOrNumber()) out.append(ch);
    }
    return out;
}

QStringList extractAnchorDomainTokens(const QString& anchorName)
{
    static const QStringList kStopWords = {
        QStringLiteral("base"), QStringLiteral("upper"), QStringLiteral("lower"),
        QStringLiteral("mount"), QStringLiteral("bracket"), QStringLiteral("frame"),
        QStringLiteral("left"), QStringLiteral("right"), QStringLiteral("rear"), QStringLiteral("front")
    };
    QStringList rawTokens;
    QString cur;
    for (QChar ch : anchorName.toLower()) {
        if (ch.isLetterOrNumber()) {
            cur.append(ch);
        } else if (!cur.isEmpty()) {
            rawTokens.append(cur);
            cur.clear();
        }
    }
    if (!cur.isEmpty()) rawTokens.append(cur);

    QStringList core;
    for (const QString& t : rawTokens) {
        if (t.size() >= 3 && !kStopWords.contains(t)) core.append(t);
    }
    return core.isEmpty() ? rawTokens : core;
}

double distPointToAxisLine(const Eigen::Vector3d& p,
                           const Eigen::Vector3d& linePt,
                           const Eigen::Vector3d& unitDir) noexcept
{
    const Eigen::Vector3d rel = p - linePt;
    return (rel - rel.dot(unitDir) * unitDir).norm();
}

bool isInwardCylindricalFace(const TopoDS_Face& face, const gp_Cylinder& cyl)
{
    try {
        BRepAdaptor_Surface surf(face);
        const double uMid = 0.5 * (surf.FirstUParameter() + surf.LastUParameter());
        const double vMid = 0.5 * (surf.FirstVParameter() + surf.LastVParameter());
        BRepLProp_SLProps slp(surf, uMid, vMid, 1, 1e-6);
        if (slp.IsNormalDefined()) {
            const gp_Pnt p = slp.Value();
            gp_Dir n = slp.Normal();
            if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
            const gp_Pnt loc = cyl.Location();
            const gp_Dir ax = cyl.Axis().Direction();
            const Eigen::Vector3d pVec(p.X(), p.Y(), p.Z());
            const Eigen::Vector3d oVec(loc.X(), loc.Y(), loc.Z());
            const Eigen::Vector3d dVec(ax.X(), ax.Y(), ax.Z());
            const Eigen::Vector3d nVec(n.X(), n.Y(), n.Z());
            const Eigen::Vector3d rel = pVec - oVec;
            const Eigen::Vector3d rad = rel - rel.dot(dVec) * dVec;
            if (rad.norm() > 1e-6) return nVec.dot(rad) < -0.5 * rad.norm();
        }
    } catch (const Standard_Failure&) {
    }
    return cyl.Position().Direct()
        ? (face.Orientation() == TopAbs_REVERSED)
        : (face.Orientation() == TopAbs_FORWARD);
}

std::vector<InwardCylindricalBore> extractInwardCylindricalBores(const TopoDS_Shape& shape)
{
    std::vector<InwardCylindricalBore> raw;
    if (shape.IsNull()) return raw;

    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(shape, TopAbs_FACE, faceMap);
    for (int i = 1; i <= faceMap.Extent(); ++i) {
        const TopoDS_Face face = TopoDS::Face(faceMap(i));
        if (face.IsNull()) continue;
        try {
            BRepAdaptor_Surface surf(face);
            if (surf.GetType() != GeomAbs_Cylinder) continue;
            const gp_Cylinder cyl = surf.Cylinder();
            if (!isInwardCylindricalFace(face, cyl)) continue;

            const double uSpan = std::abs(surf.LastUParameter() - surf.FirstUParameter());
            const double v0 = std::min(surf.FirstVParameter(), surf.LastVParameter());
            const double v1 = std::max(surf.FirstVParameter(), surf.LastVParameter());
            if (!std::isfinite(uSpan) || !std::isfinite(v0) || !std::isfinite(v1) || (v1 - v0) <= 1e-4) continue;

            const gp_Pnt loc = cyl.Location();
            const gp_Dir ax = cyl.Axis().Direction();
            const Eigen::Vector3d o(loc.X(), loc.Y(), loc.Z());
            const Eigen::Vector3d d = Eigen::Vector3d(ax.X(), ax.Y(), ax.Z()).normalized();
            const Eigen::Vector3d center = o + (0.5 * (v0 + v1)) * d;
            const double dia = 2.0 * cyl.Radius();

            bool merged = false;
            for (auto& b : raw) {
                if (std::abs(b.diameterMm - dia) <= 0.08 &&
                    std::abs(b.axisDir.dot(d)) >= 0.999 &&
                    distPointToAxisLine(center, b.originMm, b.axisDir) <= 0.08) {
                    const double p0 = (o + v0 * d - b.originMm).dot(b.axisDir);
                    const double p1 = (o + v1 * d - b.originMm).dot(b.axisDir);
                    const double lo = std::min(p0, p1);
                    const double hi = std::max(p0, p1);
                    const double curLo = -0.5 * b.axialSpanMm;
                    const double curHi = 0.5 * b.axialSpanMm;
                    if (hi >= curLo - 0.5 && lo <= curHi + 0.5) {
                        const double newLo = std::min(curLo, lo);
                        const double newHi = std::max(curHi, hi);
                        b.originMm += 0.5 * (newLo + newHi) * b.axisDir;
                        b.axialSpanMm = newHi - newLo;
                        b.totalAngleRad += uSpan;
                        merged = true;
                        break;
                    }
                }
            }
            if (!merged) {
                InwardCylindricalBore b;
                b.originMm = center;
                b.axisDir = d;
                b.diameterMm = dia;
                b.axialSpanMm = v1 - v0;
                b.totalAngleRad = uSpan;
                b.vMin = v0;
                b.vMax = v1;
                raw.push_back(b);
            }
        } catch (const Standard_Failure&) {
        }
    }

    std::vector<InwardCylindricalBore> fullBores;
    for (const auto& b : raw) {
        if (b.totalAngleRad >= 1.75 * kPi) fullBores.push_back(b);
    }
    return fullBores;
}

bool extractBestPlanarMountFace(const std::vector<TopoDS_Shape>& shapes,
                                const Eigen::Vector3d& expectedOrigin,
                                const Eigen::Vector3d& expectedAxis,
                                Eigen::Vector3d& outOrigin,
                                Eigen::Vector3d& outNormal)
{
    bool found = false;
    double bestScore = -1e18;
    for (const auto& shape : shapes) {
        if (shape.IsNull()) continue;
        TopTools_IndexedMapOfShape faceMap;
        TopExp::MapShapes(shape, TopAbs_FACE, faceMap);
        for (int i = 1; i <= faceMap.Extent(); ++i) {
            const TopoDS_Face face = TopoDS::Face(faceMap(i));
            try {
                BRepAdaptor_Surface surf(face);
                if (surf.GetType() != GeomAbs_Plane) continue;
                gp_Dir n = surf.Plane().Axis().Direction();
                if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
                const Eigen::Vector3d nVec = Eigen::Vector3d(n.X(), n.Y(), n.Z()).normalized();
                const double align = nVec.dot(expectedAxis);
                if (align < 0.50) continue;

                GProp_GProps sp;
                BRepGProp::SurfaceProperties(face, sp);
                const double area = std::abs(sp.Mass());
                if (area <= 1e-4) continue;
                const gp_Pnt c = sp.CentreOfMass();
                const Eigen::Vector3d cVec(c.X(), c.Y(), c.Z());
                const double planeDist = std::abs((cVec - expectedOrigin).dot(expectedAxis));
                const double score = align * 100.0 + std::log10(std::max(1.0, area)) * 10.0 - planeDist * 0.5;
                if (score > bestScore) {
                    bestScore = score;
                    outOrigin = cVec;
                    outNormal = nVec;
                    found = true;
                }
            } catch (const Standard_Failure&) {
            }
        }
    }
    return found;
}

} // namespace detail

QJsonObject HardpointAttribution::toJson() const
{
    QJsonObject o{
        {QStringLiteral("name"), name},
        {QStringLiteral("required"), required},
        {QStringLiteral("found"), found},
        {QStringLiteral("matchedEntity"), matchedEntity},
        {QStringLiteral("expectedOriginMm"), detail::contractVec3Json(expectedOriginMm)},
        {QStringLiteral("actualOriginMm"), detail::contractVec3Json(actualOriginMm)},
        {QStringLiteral("expectedAxis"), detail::contractVec3Json(expectedAxis)},
        {QStringLiteral("actualAxis"), detail::contractVec3Json(actualAxis)},
        {QStringLiteral("positionErrorMm"), std::round(positionErrorMm * 1e4) / 1e4},
        {QStringLiteral("positionToleranceMm"), positionToleranceMm},
        {QStringLiteral("marginMm"), std::round(marginMm * 1e4) / 1e4},
        {QStringLiteral("axisErrorDeg"), std::round(axisErrorDeg * 1e4) / 1e4},
        {QStringLiteral("axisToleranceDeg"), axisToleranceDeg},
        {QStringLiteral("marginDeg"), std::round(marginDeg * 1e4) / 1e4},
        {QStringLiteral("passed"), passed}
    };
    if (hasBoreCheck) {
        o[QStringLiteral("expectedBoreDiaMm")] = expectedBoreDiaMm;
        o[QStringLiteral("actualBoreDiaMm")] = std::round(actualBoreDiaMm * 1e4) / 1e4;
        o[QStringLiteral("coaxialErrorMm")] = std::round(coaxialErrorMm * 1e4) / 1e4;
        o[QStringLiteral("coaxialToleranceMm")] = coaxialToleranceMm;
        o[QStringLiteral("coaxialMarginMm")] = std::round(coaxialMarginMm * 1e4) / 1e4;
    }
    return o;
}

QJsonObject ContractComplianceReport::toJson() const
{
    QJsonArray hpArr;
    for (const auto& h : hardpoints) hpArr.append(h.toJson());
    QJsonArray diagArr;
    for (const auto& d : diagnostics) diagArr.append(d.toJson());
    return QJsonObject{
        {QStringLiteral("evaluated"), evaluated},
        {QStringLiteral("contractPassed"), contractPassed},
        {QStringLiteral("contractId"), contractId},
        {QStringLiteral("hardwareRelease"), hardwareRelease},
        {QStringLiteral("distinctTubeCount"), distinctTubeCount},
        {QStringLiteral("distinctSolidCount"), distinctSolidCount},
        {QStringLiteral("overallExtentMm"), detail::contractVec3Json(overallExtentMm)},
        {QStringLiteral("estimatedWheelbaseMm"), std::round(estimatedWheelbaseMm * 100.0) / 100.0},
        {QStringLiteral("hardpoints"), hpArr},
        {QStringLiteral("diagnostics"), diagArr}
    };
}

bool ContractComplianceVerifier::loadContractFile(const QString& filePath,
                                                  QJsonObject& outContract,
                                                  QString* errorOut)
{
    outContract = {};
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QStringLiteral("Cannot open contract file: %1").arg(filePath);
        return false;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) *errorOut = QStringLiteral("Invalid contract JSON: %1").arg(pe.errorString());
        return false;
    }
    outContract = doc.object();
    return true;
}

QStringList ContractComplianceVerifier::extractClassATigKeywords(const QJsonObject& contractJson)
{
    QStringList out;
    const QJsonObject tierA = contractJson.value(QStringLiteral("tierA_HardGates")).toObject();
    const QJsonObject hp = tierA.contains(QStringLiteral("hardpoints"))
        ? tierA.value(QStringLiteral("hardpoints")).toObject()
        : contractJson.value(QStringLiteral("hardpoints")).toObject();
    for (const QJsonValue& v : hp.value(QStringLiteral("anchors")).toArray()) {
        const QJsonObject a = v.toObject();
        if (a.value(QStringLiteral("structuralClass")).toString().compare(QLatin1String("ClassA"), Qt::CaseInsensitive) == 0) {
            for (const QString& tok : detail::extractAnchorDomainTokens(a.value(QStringLiteral("name")).toString())) {
                if (!out.contains(tok, Qt::CaseInsensitive)) out.append(tok);
            }
        }
    }
    return out;
}

VerifyOptions ContractComplianceVerifier::parseVerifyOptionsJson(const QJsonObject& vo)
{
    VerifyOptions opts;
    if (vo.contains(QStringLiteral("checkStlClearance"))) opts.checkStlClearance = vo.value(QStringLiteral("checkStlClearance")).toBool(true);
    if (vo.contains(QStringLiteral("minRequiredStlClearanceMm"))) opts.minRequiredStlClearanceMm = vo.value(QStringLiteral("minRequiredStlClearanceMm")).toDouble(-0.05);
    if (vo.contains(QStringLiteral("stlSampleStepMm"))) opts.stlSampleStepMm = vo.value(QStringLiteral("stlSampleStepMm")).toDouble(6.0);
    if (vo.contains(QStringLiteral("adaptiveStlThresholdMm"))) opts.adaptiveStlThresholdMm = vo.value(QStringLiteral("adaptiveStlThresholdMm")).toDouble(12.0);
    if (vo.contains(QStringLiteral("adaptiveStlFineStepMm"))) opts.adaptiveStlFineStepMm = vo.value(QStringLiteral("adaptiveStlFineStepMm")).toDouble(2.0);
    if (vo.contains(QStringLiteral("expectFlatPlate"))) opts.expectFlatPlate = vo.value(QStringLiteral("expectFlatPlate")).toBool(false);
    if (vo.contains(QStringLiteral("maxAllowedTigBlockedPoints"))) opts.maxAllowedTigBlockedPoints = vo.value(QStringLiteral("maxAllowedTigBlockedPoints")).toInt(4);
    if (vo.contains(QStringLiteral("maxAllowedClassATigBlockedPoints"))) opts.maxAllowedClassATigBlockedPoints = vo.value(QStringLiteral("maxAllowedClassATigBlockedPoints")).toInt(0);
    if (vo.contains(QStringLiteral("expectedTargetVolumeMm3"))) opts.expectedTargetVolumeMm3 = vo.value(QStringLiteral("expectedTargetVolumeMm3")).toDouble(0.0);
    if (vo.contains(QStringLiteral("visualOutputDir"))) opts.visualOutputDir = vo.value(QStringLiteral("visualOutputDir")).toString();
    if (vo.contains(QStringLiteral("includeOrthoPngBase64"))) opts.includeOrthoPngBase64 = vo.value(QStringLiteral("includeOrthoPngBase64")).toBool(false);
    if (vo.contains(QStringLiteral("includeHlrSvg"))) opts.includeHlrSvg = vo.value(QStringLiteral("includeHlrSvg")).toBool(false);
    if (vo.contains(QStringLiteral("orthoImageSizePx"))) opts.orthoImageSizePx = std::clamp(vo.value(QStringLiteral("orthoImageSizePx")).toInt(1024), 256, 2048);
    if (vo.contains(QStringLiteral("visualSensorsOnlyOnPha1Pass"))) opts.visualSensorsOnlyOnPha1Pass = vo.value(QStringLiteral("visualSensorsOnlyOnPha1Pass")).toBool(true);
    if (vo.value(QStringLiteral("roiBoxMm")).isObject()) {
        const QJsonObject rb = vo.value(QStringLiteral("roiBoxMm")).toObject();
        const QJsonArray mn = rb.value(QStringLiteral("min")).toArray();
        const QJsonArray mx = rb.value(QStringLiteral("max")).toArray();
        if (mn.size() == 3 && mx.size() == 3) {
            opts.hasRoiBox = true;
            opts.roiMinMm = Eigen::Vector3d(mn[0].toDouble(), mn[1].toDouble(), mn[2].toDouble());
            opts.roiMaxMm = Eigen::Vector3d(mx[0].toDouble(), mx[1].toDouble(), mx[2].toDouble());
        }
    }
    for (const QJsonValue& fv : vo.value(QStringLiteral("focusHandles")).toArray()) {
        const QString h = fv.toString().trimmed();
        if (!h.isEmpty()) opts.focusHandles.append(h);
    }
    for (const QJsonValue& kv : vo.value(QStringLiteral("classATigRoleKeywords")).toArray()) {
        const QString k = kv.toString().trimmed();
        if (!k.isEmpty()) opts.classATigRoleKeywords.append(k);
    }
    if (vo.contains(QStringLiteral("contractJson"))) {
        const QJsonValue cjVal = vo.value(QStringLiteral("contractJson"));
        if (cjVal.isObject() && !cjVal.toObject().isEmpty()) {
            opts.contractJson = cjVal.toObject();
        } else {
            opts.contractJson = QJsonObject{{QStringLiteral("_loadError"),
                QStringLiteral("contractJson must be a non-empty JSON object (Fail-Closed).")}};
        }
    } else if (vo.contains(QStringLiteral("contractPath"))) {
        QJsonObject loaded;
        QString loadErr;
        if (loadContractFile(vo.value(QStringLiteral("contractPath")).toString(), loaded, &loadErr)) {
            opts.contractJson = loaded;
        } else {
            opts.contractJson = QJsonObject{{QStringLiteral("_loadError"), loadErr}};
        }
    }
    return opts;
}

} // namespace TubeCAD::Workspace
