// libs/TubeCAD.Workspace/src/ContractComplianceVerifier.cpp
// Layer 2 Fail-Closed Vehicle Contract Compliance Verifier (Phase P0-2, ZERO VTK/QtGui/QtWidgets).
#include <TubeCAD/Workspace/ContractComplianceVerifier.h>
#include "ContractBRepExtractors.h"

#include <TubeCAD/Model/Features/IFeature.h>

#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>

#include <QJsonArray>

#include <algorithm>
#include <cmath>
#include <vector>

namespace TubeCAD::Workspace {

namespace {

constexpr double kPi = 3.14159265358979323846;

bool readVec3(const QJsonValue& val, Eigen::Vector3d& out)
{
    if (!val.isArray()) return false;
    const QJsonArray a = val.toArray();
    if (a.size() != 3 || !a[0].isDouble() || !a[1].isDouble() || !a[2].isDouble()) return false;
    out = Eigen::Vector3d(a[0].toDouble(), a[1].toDouble(), a[2].toDouble());
    return out.allFinite();
}

bool readRuleDouble(const QJsonObject& obj, const QString& key, double& out)
{
    if (!obj.contains(key)) return false;
    const QJsonValue v = obj.value(key);
    if (v.isDouble() && std::isfinite(v.toDouble())) {
        out = v.toDouble();
        return true;
    }
    if (v.isObject()) {
        const QJsonValue inner = v.toObject().value(QStringLiteral("value"));
        if (inner.isDouble() && std::isfinite(inner.toDouble())) {
            out = inner.toDouble();
            return true;
        }
    }
    return false;
}

struct NamedEntity {
    QString handle;
    QString primaryName;
    QStringList allNames;
    bool isTube = false;
    TopoDS_Shape shape;
    const TubeCore::TubeFrameMember* tube = nullptr;
};

int scoreEntityAnchorMatch(const NamedEntity& ent, const QString& anchorName)
{
    const QString normAnchor = detail::normalizeContractId(anchorName);
    const QStringList coreTokens = detail::extractAnchorDomainTokens(anchorName);
    int best = 0;
    for (const QString& rawName : ent.allNames) {
        const QString normName = detail::normalizeContractId(rawName);
        if (normName.size() < 4) continue;
        if (normName == normAnchor) return 100;
        if (normName.contains(normAnchor)) {
            best = std::max(best, 85);
            continue;
        }
        int matched = 0;
        for (const QString& tok : coreTokens) {
            if (normName.contains(tok)) ++matched;
        }
        if (matched == coreTokens.size() && matched > 0) {
            best = std::max(best, 75);
        } else if (coreTokens.size() >= 2 && matched >= 1) {
            for (const QString& tok : coreTokens) {
                if (normName.contains(tok) &&
                    (tok == QLatin1String("headtube") || tok == QLatin1String("swingarm") ||
                     tok == QLatin1String("motor") || tok == QLatin1String("battery") ||
                     tok == QLatin1String("shock"))) {
                    best = std::max(best, 60 + 10 * matched);
                }
            }
        }
    }
    return best;
}

bool roleMatchesEntity(const QString& requiredRole, const NamedEntity& ent)
{
    const QString nr = detail::normalizeContractId(requiredRole);
    if (nr.isEmpty()) return false;
    for (const QString& rawName : ent.allNames) {
        const QString nn = detail::normalizeContractId(rawName);
        if (nn.size() < 4) continue;
        if (nn == nr || nn.contains(nr)) return true;
    }
    return false;
}

void pushDiag(ContractComplianceReport& rep,
              const QString& code,
              const QString& sourceId,
              const QString& message,
              QJsonObject details = {})
{
    rep.diagnostics.push_back({QStringLiteral("ERROR"), code, sourceId, message, std::move(details)});
}

} // namespace

ContractComplianceReport ContractComplianceVerifier::evaluate(
    const CadWorkspaceDocument& ws,
    const QJsonObject& contractJson)
{
    ContractComplianceReport rep;
    rep.evaluated = true;
    rep.contractPassed = false; // Fail-Closed!
    rep.contractId = contractJson.value(QStringLiteral("contractId")).toString();

    // === Gate 1: Schema & Provenance Guard (Fail-Closed) ===
    if (contractJson.isEmpty() || contractJson.contains(QStringLiteral("_loadError"))) {
        pushDiag(rep, QStringLiteral("ERR_CONTRACT_UNMEASURED"), QStringLiteral("Contract"),
                 contractJson.value(QStringLiteral("_loadError")).toString(QStringLiteral("Contract JSON is empty or unreadable.")));
        return rep;
    }
    if (!contractJson.contains(QStringLiteral("hardwareRelease")) || !contractJson.value(QStringLiteral("hardwareRelease")).isBool()) {
        pushDiag(rep, QStringLiteral("ERR_CONTRACT_UNMEASURED"), QStringLiteral("Contract"),
                 QStringLiteral("Missing required boolean field 'hardwareRelease'."));
        return rep;
    }
    rep.hardwareRelease = contractJson.value(QStringLiteral("hardwareRelease")).toBool(true);
    if (rep.hardwareRelease) {
        pushDiag(rep, QStringLiteral("ERR_HARDWARE_RELEASE_FORBIDDEN"), QStringLiteral("Contract"),
                 QStringLiteral("hardwareRelease MUST remain false until physical prototype and lab qualification."));
        return rep;
    }
    const QJsonObject coordFrame = contractJson.value(QStringLiteral("coordinateFrame")).toObject();
    if (coordFrame.isEmpty() || coordFrame.value(QStringLiteral("unitsLength")).toString() != QLatin1String("mm")) {
        pushDiag(rep, QStringLiteral("ERR_CONTRACT_UNMEASURED"), QStringLiteral("Contract"),
                 QStringLiteral("Missing or non-mm 'coordinateFrame' specification."));
        return rep;
    }

    const QJsonObject tierA = contractJson.value(QStringLiteral("tierA_HardGates")).toObject();
    const QJsonObject hpObj = tierA.contains(QStringLiteral("hardpoints"))
        ? tierA.value(QStringLiteral("hardpoints")).toObject()
        : contractJson.value(QStringLiteral("hardpoints")).toObject();
    const QJsonObject asmObj = tierA.contains(QStringLiteral("assemblyIntegrity"))
        ? tierA.value(QStringLiteral("assemblyIntegrity")).toObject()
        : contractJson.value(QStringLiteral("assemblyIntegrity")).toObject();
    const QJsonObject envObj = tierA.contains(QStringLiteral("envelopeAndRegulatory"))
        ? tierA.value(QStringLiteral("envelopeAndRegulatory")).toObject()
        : contractJson.value(QStringLiteral("envelopeAndRegulatory")).toObject();

    const QJsonArray anchors = hpObj.value(QStringLiteral("anchors")).toArray();
    const double defaultPosTol = hpObj.value(QStringLiteral("positionToleranceMm")).toDouble(-1.0);
    const double defaultAxisTol = hpObj.value(QStringLiteral("axisAngleToleranceDeg")).toDouble(-1.0);
    double maxL = 0.0, maxW = 0.0, maxH = 0.0, minWb = 0.0;
    const bool hasValidEnvelope = !envObj.isEmpty() &&
        readRuleDouble(envObj, QStringLiteral("overallLengthMaxMm"), maxL) && maxL > 0.0 &&
        readRuleDouble(envObj, QStringLiteral("overallWidthMaxMm"), maxW) && maxW > 0.0 &&
        readRuleDouble(envObj, QStringLiteral("overallHeightMaxMm"), maxH) && maxH > 0.0 &&
        readRuleDouble(envObj, QStringLiteral("wheelbaseMinMm"), minWb) && minWb > 0.0;
    if (hpObj.isEmpty() || anchors.isEmpty() || !(defaultPosTol > 0.0) || !(defaultAxisTol > 0.0) ||
        asmObj.isEmpty() || !asmObj.value(QStringLiteral("forbidMonolithicCollapse")).isBool() ||
        !hasValidEnvelope) {
        pushDiag(rep, QStringLiteral("ERR_CONTRACT_UNMEASURED"), QStringLiteral("Contract"),
                 QStringLiteral("Contract missing or null required Tier-A hardpoints/assemblyIntegrity/envelopeAndRegulatory fields."));
        return rep;
    }

    // Collect visible tubes and active solid bodies
    std::vector<NamedEntity> entities;
    Bnd_Box overallBox;

    const auto& hiddenTubes = ws.hiddenTubeMemberIds();
    for (const auto& tm : ws.tubeAssembly().members()) {
        if (std::find(hiddenTubes.begin(), hiddenTubes.end(), tm.id) != hiddenTubes.end()) continue;
        if (tm.activeShape().IsNull()) continue;
        ++rep.distinctTubeCount;
        NamedEntity ne{QStringLiteral("T%1").arg(tm.id), tm.name(),
                       {tm.name(), QStringLiteral("T%1").arg(tm.id)}, true, tm.activeShape(), &tm};
        BRepBndLib::Add(ne.shape, overallBox);
        entities.push_back(std::move(ne));
    }
    for (const auto& b : ws.partDocument().bodyRegistry().activeBodies()) {
        if (b.shape.IsNull()) continue;
        ++rep.distinctSolidCount;
        NamedEntity ne{QStringLiteral("B%1").arg(b.bodyId), b.name,
                       {b.name, QStringLiteral("B%1").arg(b.bodyId)}, false, b.shape, nullptr};
        if (const auto* f = ws.partDocument().feature(b.sourceFeatureId)) ne.allNames.append(f->name());
        if (const auto* f = ws.partDocument().feature(b.lastFeatureId)) ne.allNames.append(f->name());
        BRepBndLib::Add(ne.shape, overallBox);
        entities.push_back(std::move(ne));
    }

    // === Gate 2: Anti-Monolithic Assembly Integrity ===
    const bool forbidMono = asmObj.value(QStringLiteral("forbidMonolithicCollapse")).toBool(true);
    const int minTubes = asmObj.value(QStringLiteral("minDistinctTubeMembers")).toInt(0);
    const int minSolids = asmObj.value(QStringLiteral("minDistinctSolidComponents")).toInt(0);
    if (forbidMono && ((rep.distinctTubeCount + rep.distinctSolidCount) <= 1 ||
                       rep.distinctTubeCount < minTubes || rep.distinctSolidCount < minSolids)) {
        pushDiag(rep, QStringLiteral("ERR_MONOLITHIC_COLLAPSE"), QStringLiteral("Assembly"),
                 QStringLiteral("Assembly failed anti-monolithic integrity (tubes=%1/%2, solids=%3/%4).")
                     .arg(rep.distinctTubeCount).arg(minTubes).arg(rep.distinctSolidCount).arg(minSolids),
                 QJsonObject{{QStringLiteral("distinctTubeCount"), rep.distinctTubeCount},
                             {QStringLiteral("distinctSolidCount"), rep.distinctSolidCount},
                             {QStringLiteral("minDistinctTubeMembers"), minTubes},
                             {QStringLiteral("minDistinctSolidComponents"), minSolids}});
    }
    for (const QJsonValue& rv : asmObj.value(QStringLiteral("requiredNamedRoles")).toArray()) {
        const QString roleName = rv.toString().trimmed();
        if (roleName.isEmpty()) continue;
        const bool ok = std::any_of(entities.begin(), entities.end(),
                                    [&](const NamedEntity& e) { return roleMatchesEntity(roleName, e); });
        if (!ok) {
            pushDiag(rep, QStringLiteral("ERR_MISSING_REQUIRED_ROLE"), roleName,
                     QStringLiteral("Required named assembly component '%1' is missing.").arg(roleName));
        }
    }

    // === Gate 3 & 4: Hardpoints + SE(3) Coaxiality (TopAbs_REVERSED Bore Classification) ===
    bool hasHeadtube = false;
    Eigen::Vector3d headtubeActualOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d headtubeActualAxis = Eigen::Vector3d::UnitZ();

    for (const QJsonValue& av : anchors) {
        const QJsonObject ao = av.toObject();
        HardpointAttribution ha;
        ha.name = ao.value(QStringLiteral("name")).toString();
        ha.required = ao.value(QStringLiteral("required")).toBool(true);
        ha.positionToleranceMm = ao.value(QStringLiteral("positionToleranceMm")).toDouble(defaultPosTol);
        ha.axisToleranceDeg = ao.value(QStringLiteral("axisAngleToleranceDeg")).toDouble(defaultAxisTol);

        if (!readVec3(ao.value(QStringLiteral("expectedOriginMm")), ha.expectedOriginMm) ||
            !readVec3(ao.value(QStringLiteral("expectedAxis")), ha.expectedAxis) ||
            ha.expectedAxis.norm() <= 1e-9) {
            pushDiag(rep, QStringLiteral("ERR_CONTRACT_UNMEASURED"), ha.name,
                     QStringLiteral("Hardpoint '%1' missing valid expectedOriginMm or expectedAxis.").arg(ha.name));
            rep.hardpoints.push_back(ha);
            continue;
        }
        ha.expectedAxis.normalize();

        const double reqBoreDia = ao.value(QStringLiteral("boreDiameterMm")).toDouble(0.0);
        const double reqCoaxTol = ao.value(QStringLiteral("coaxialToleranceMm")).toDouble(0.0);
        const double chainLatTol = ao.value(QStringLiteral("chainLineLateralToleranceMm")).toDouble(0.0);
        ha.hasBoreCheck = (reqBoreDia > 0.0 || reqCoaxTol > 0.0);
        ha.expectedBoreDiaMm = reqBoreDia;
        ha.coaxialToleranceMm = reqCoaxTol;

        int bestScore = 0;
        std::vector<std::pair<int, const NamedEntity*>> scored;
        for (const auto& e : entities) {
            const int sc = scoreEntityAnchorMatch(e, ha.name);
            if (sc > 0) {
                bestScore = std::max(bestScore, sc);
                scored.emplace_back(sc, &e);
            }
        }
        std::vector<const NamedEntity*> matched;
        std::vector<TopoDS_Shape> matchedShapes;
        for (const auto& [sc, e] : scored) {
            if (sc >= bestScore - 5) {
                matched.push_back(e);
                matchedShapes.push_back(e->shape);
            }
        }

        if (matched.empty()) {
            ha.found = false;
            ha.passed = !ha.required;
            if (ha.required) {
                pushDiag(rep, QStringLiteral("ERR_HARDPOINT_MISSING"), ha.name,
                         QStringLiteral("Required hardpoint '%1' has no matching B-Rep entity.").arg(ha.name));
            }
            rep.hardpoints.push_back(ha);
            continue;
        }

        ha.found = true;
        ha.matchedEntity = QStringLiteral("%1 (%2)").arg(matched.front()->handle, matched.front()->primaryName);

        std::vector<detail::InwardCylindricalBore> allBores;
        for (const auto* me : matched) {
            const auto bores = detail::extractInwardCylindricalBores(me->shape);
            allBores.insert(allBores.end(), bores.begin(), bores.end());
        }

        bool geomExtracted = false;
        bool boreFailed = false;
        if (ha.hasBoreCheck) {
            std::vector<detail::InwardCylindricalBore> targetBores;
            if (reqBoreDia > 0.0) {
                for (const auto& b : allBores) { if (std::abs(b.diameterMm - reqBoreDia) <= 1.5) targetBores.push_back(b); }
                if (targetBores.empty()) {
                    for (const auto& b : allBores) { if (std::abs(b.diameterMm - reqBoreDia) <= 5.0) targetBores.push_back(b); }
                }
            } else {
                targetBores = allBores;
            }
            if (targetBores.size() > 2) {
                std::vector<detail::InwardCylindricalBore> nearAxis;
                const double nearRad = std::max(15.0, 0.5 * reqBoreDia + 5.0);
                for (const auto& b : targetBores) {
                    if (detail::distPointToAxisLine(b.originMm, ha.expectedOriginMm, ha.expectedAxis) <= nearRad) nearAxis.push_back(b);
                }
                if (!nearAxis.empty()) targetBores = std::move(nearAxis);
            }
            if (targetBores.empty()) {
                boreFailed = true;
                pushDiag(rep, QStringLiteral("ERR_COAXIALITY_EXCEEDED"), ha.name,
                         QStringLiteral("Hardpoint '%1' lacks required TopAbs_REVERSED inward cylindrical bore (dia %2 mm).")
                             .arg(ha.name).arg(reqBoreDia, 0, 'f', 2));
            } else {
                Eigen::Vector3d axisSum = Eigen::Vector3d::Zero(), originSum = Eigen::Vector3d::Zero();
                double diaSum = 0.0, maxDiaDev = 0.0, worstDia = targetBores.front().diameterMm;
                for (auto& b : targetBores) {
                    if (b.axisDir.dot(ha.expectedAxis) < 0.0) b.axisDir = -b.axisDir;
                    axisSum += std::max(0.1, b.axialSpanMm) * b.axisDir;
                    originSum += b.originMm;
                    diaSum += b.diameterMm;
                    const double dev = std::abs(b.diameterMm - reqBoreDia);
                    if (dev > maxDiaDev) { maxDiaDev = dev; worstDia = b.diameterMm; }
                }
                ha.actualAxis = (axisSum.norm() > 1e-9) ? Eigen::Vector3d(axisSum.normalized()) : ha.expectedAxis;
                ha.actualOriginMm = originSum / static_cast<double>(targetBores.size());
                ha.actualBoreDiaMm = diaSum / static_cast<double>(targetBores.size());
                geomExtracted = true;

                double maxCoax = 0.0;
                double maxPairAngleDeg = 0.0;
                for (std::size_t i = 0; i < targetBores.size(); ++i) {
                    const Eigen::Vector3d iP0 = targetBores[i].originMm - 0.5 * targetBores[i].axialSpanMm * targetBores[i].axisDir;
                    const Eigen::Vector3d iP1 = targetBores[i].originMm + 0.5 * targetBores[i].axialSpanMm * targetBores[i].axisDir;
                    for (std::size_t j = i + 1; j < targetBores.size(); ++j) {
                        const Eigen::Vector3d jP0 = targetBores[j].originMm - 0.5 * targetBores[j].axialSpanMm * targetBores[j].axisDir;
                        const Eigen::Vector3d jP1 = targetBores[j].originMm + 0.5 * targetBores[j].axialSpanMm * targetBores[j].axisDir;
                        const double d1 = std::max(detail::distPointToAxisLine(iP0, targetBores[j].originMm, targetBores[j].axisDir),
                                                   detail::distPointToAxisLine(iP1, targetBores[j].originMm, targetBores[j].axisDir));
                        const double d2 = std::max(detail::distPointToAxisLine(jP0, targetBores[i].originMm, targetBores[i].axisDir),
                                                   detail::distPointToAxisLine(jP1, targetBores[i].originMm, targetBores[i].axisDir));
                        maxCoax = std::max({maxCoax, d1, d2});
                        const double pCos = std::clamp(std::abs(targetBores[i].axisDir.dot(targetBores[j].axisDir)), 0.0, 1.0);
                        maxPairAngleDeg = std::max(maxPairAngleDeg, std::acos(pCos) * (180.0 / kPi));
                    }
                }
                ha.coaxialErrorMm = maxCoax;
                ha.coaxialMarginMm = reqCoaxTol - maxCoax;
                if ((reqCoaxTol > 0.0 && maxCoax > reqCoaxTol) || maxPairAngleDeg > ha.axisToleranceDeg) {
                    boreFailed = true;
                    pushDiag(rep, QStringLiteral("ERR_COAXIALITY_EXCEEDED"), ha.name,
                             QStringLiteral("Hardpoint '%1' bore SE(3) coaxiality error %2 mm / %3 deg exceeds limit (%4 mm / %5 deg).")
                                 .arg(ha.name).arg(maxCoax, 0, 'f', 3).arg(maxPairAngleDeg, 0, 'f', 3)
                                 .arg(reqCoaxTol, 0, 'f', 3).arg(ha.axisToleranceDeg, 0, 'f', 3),
                             QJsonObject{{QStringLiteral("coaxialErrorMm"), maxCoax},
                                         {QStringLiteral("pairAxisAngleDeg"), maxPairAngleDeg},
                                         {QStringLiteral("coaxialToleranceMm"), reqCoaxTol},
                                         {QStringLiteral("coaxialMarginMm"), ha.coaxialMarginMm}});
                }
                if (reqBoreDia > 0.0 && maxDiaDev > 0.50) {
                    boreFailed = true;
                    pushDiag(rep, QStringLiteral("ERR_COAXIALITY_EXCEEDED"), ha.name,
                             QStringLiteral("Hardpoint '%1' individual bore diameter %2 mm differs from expected %3 mm.")
                                 .arg(ha.name).arg(worstDia, 0, 'f', 2).arg(reqBoreDia, 0, 'f', 2));
                }
            }
        } else {
            std::vector<detail::InwardCylindricalBore> alignedBores;
            for (const auto& b : allBores) {
                if (std::abs(b.axisDir.dot(ha.expectedAxis)) >= 0.90) alignedBores.push_back(b);
            }
            if (!alignedBores.empty()) {
                Eigen::Vector3d axisSum = Eigen::Vector3d::Zero(), orgSum = Eigen::Vector3d::Zero();
                for (auto& b : alignedBores) {
                    if (b.axisDir.dot(ha.expectedAxis) < 0.0) b.axisDir = -b.axisDir;
                    axisSum += std::max(0.1, b.axialSpanMm) * b.axisDir;
                    orgSum += b.originMm;
                }
                ha.actualAxis = axisSum.normalized();
                ha.actualOriginMm = orgSum / static_cast<double>(alignedBores.size());
                geomExtracted = true;
            } else if (detail::extractBestPlanarMountFace(matchedShapes, ha.expectedOriginMm, ha.expectedAxis, ha.actualOriginMm, ha.actualAxis)) {
                geomExtracted = true;
            } else if (matched.front()->isTube && matched.front()->tube &&
                       matched.front()->tube->kind == TubeCore::TubeMemberKind::CutWeldMember) {
                const auto& cw = matched.front()->tube->cutWeldSpec;
                ha.actualOriginMm = 0.5 * (cw.startPoint + cw.endPoint);
                ha.actualAxis = (cw.endPoint - cw.startPoint).normalized();
                if (ha.actualAxis.dot(ha.expectedAxis) < 0.0) ha.actualAxis = -ha.actualAxis;
                geomExtracted = true;
            }
        }

        if (!geomExtracted) {
            ha.passed = false;
            if (!boreFailed) {
                pushDiag(rep, QStringLiteral("ERR_HARDPOINT_MISSING"), ha.name,
                         QStringLiteral("Could not extract analytic origin/axis on hardpoint '%1'.").arg(ha.name));
            }
            rep.hardpoints.push_back(ha);
            continue;
        }

        ha.positionErrorMm = (ha.actualOriginMm - ha.expectedOriginMm).norm();
        ha.marginMm = ha.positionToleranceMm - ha.positionErrorMm;
        const double cosAng = std::clamp(std::abs(ha.actualAxis.normalized().dot(ha.expectedAxis)), 0.0, 1.0);
        ha.axisErrorDeg = std::acos(cosAng) * (180.0 / kPi);
        ha.marginDeg = ha.axisToleranceDeg - ha.axisErrorDeg;

        bool posFail = (ha.positionErrorMm > ha.positionToleranceMm);
        if (chainLatTol > 0.0 && std::abs(ha.actualOriginMm.y() - ha.expectedOriginMm.y()) > chainLatTol) posFail = true;
        const bool axisFail = (ha.axisErrorDeg > ha.axisToleranceDeg);

        if (posFail) {
            pushDiag(rep, QStringLiteral("ERR_HARDPOINT_POS_EXCEEDED"), ha.name,
                     QStringLiteral("Hardpoint '%1' position error %2 mm exceeds tolerance %3 mm (margin %4 mm).")
                         .arg(ha.name).arg(ha.positionErrorMm, 0, 'f', 3).arg(ha.positionToleranceMm, 0, 'f', 3).arg(ha.marginMm, 0, 'f', 3),
                     ha.toJson());
        }
        if (axisFail) {
            pushDiag(rep, QStringLiteral("ERR_HARDPOINT_AXIS_EXCEEDED"), ha.name,
                     QStringLiteral("Hardpoint '%1' axis error %2 deg exceeds tolerance %3 deg (margin %4 deg).")
                         .arg(ha.name).arg(ha.axisErrorDeg, 0, 'f', 3).arg(ha.axisToleranceDeg, 0, 'f', 3).arg(ha.marginDeg, 0, 'f', 3),
                     ha.toJson());
        }

        ha.passed = !posFail && !axisFail && !boreFailed;
        if (detail::normalizeContractId(ha.name) == QLatin1String("headtube")) {
            hasHeadtube = true;
            headtubeActualOrigin = ha.actualOriginMm;
            headtubeActualAxis = ha.actualAxis;
        }
        rep.hardpoints.push_back(ha);
    }

    // === Gate 5: Overall Envelope Bounds (QCVN 14) ===
    if (!overallBox.IsVoid()) {
        double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
        overallBox.Get(x0, y0, z0, x1, y1, z1);
        rep.overallExtentMm = Eigen::Vector3d(x1 - x0, y1 - y0, z1 - z0);

        if (rep.overallExtentMm.x() > maxL) {
            pushDiag(rep, QStringLiteral("ERR_ENVELOPE_EXCEEDED"), QStringLiteral("Envelope"),
                     QStringLiteral("Overall length %1 mm exceeds QCVN limit %2 mm.").arg(rep.overallExtentMm.x(), 0, 'f', 1).arg(maxL, 0, 'f', 1));
        }
        if (rep.overallExtentMm.y() > maxW) {
            pushDiag(rep, QStringLiteral("ERR_ENVELOPE_EXCEEDED"), QStringLiteral("Envelope"),
                     QStringLiteral("Overall width %1 mm exceeds QCVN limit %2 mm.").arg(rep.overallExtentMm.y(), 0, 'f', 1).arg(maxW, 0, 'f', 1));
        }
        if (rep.overallExtentMm.z() > maxH) {
            pushDiag(rep, QStringLiteral("ERR_ENVELOPE_EXCEEDED"), QStringLiteral("Envelope"),
                     QStringLiteral("Overall height %1 mm exceeds QCVN limit %2 mm.").arg(rep.overallExtentMm.z(), 0, 'f', 1).arg(maxH, 0, 'f', 1));
        }
        if (hasHeadtube) {
            const double frontR = contractJson.value(QStringLiteral("oemReferenceCatalog")).toObject()
                .value(QStringLiteral("frontTire")).toObject().value(QStringLiteral("staticLoadedRadiusMm")).toDouble(248.0);
            const Eigen::Vector3d downAxis = (headtubeActualAxis.z() > 0.0) ? Eigen::Vector3d(-headtubeActualAxis) : headtubeActualAxis;
            if (std::abs(downAxis.z()) > 0.1) {
                const double t = (headtubeActualOrigin.z() - frontR) / (-downAxis.z());
                rep.estimatedWheelbaseMm = headtubeActualOrigin.x() + t * downAxis.x();
                if (rep.estimatedWheelbaseMm < minWb) {
                    pushDiag(rep, QStringLiteral("ERR_ENVELOPE_EXCEEDED"), QStringLiteral("Wheelbase"),
                             QStringLiteral("Estimated wheelbase %1 mm is below QCVN minimum %2 mm.")
                                 .arg(rep.estimatedWheelbaseMm, 0, 'f', 1).arg(minWb, 0, 'f', 1));
                }
            }
        }
    }

    rep.contractPassed = rep.diagnostics.empty() && !rep.hardpoints.empty();
    return rep;
}

} // namespace TubeCAD::Workspace
