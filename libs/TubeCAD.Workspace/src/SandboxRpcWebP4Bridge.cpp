// libs/TubeCAD.Workspace/src/SandboxRpcWebP4Bridge.cpp
// Layer 2 Web-P4 non-mutating interactive RPC bridge: cad.sheet_fold_sim & cad.surface_get_cage (ZERO VTK/QtGui).
#include "SandboxRpcWebP4Bridge.h"
#include "WorkspaceSurfaceDomainOps.h"

#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SheetMetalCore/FoldSimulationEngine.h>
#include <TubeCAD/SubDCore/SubDMultiResLod.h>
#include <TubeCAD/Workspace/WebSceneTessellator.h>

#include <QJsonArray>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace TubeCAD::Workspace::detail {

namespace {

constexpr int kRpcInvalidParams = -32602;
constexpr int kRpcApplicationError = -32000;

double r4(double v) noexcept { return std::isfinite(v) ? (std::round(v * 1e4) / 1e4) : 0.0; }

int parsePartIdParam(const QJsonObject& params, bool& outSpecified)
{
    outSpecified = params.contains(QStringLiteral("partId")) || params.contains(QStringLiteral("part"));
    if (!outSpecified) return -1;
    const QJsonValue v = params.contains(QStringLiteral("partId"))
        ? params.value(QStringLiteral("partId")) : params.value(QStringLiteral("part"));
    if (v.isDouble()) return v.toInt(-1);
    if (v.isString()) {
        QString s = v.toString().trimmed();
        if (s.startsWith(QLatin1String("SM"), Qt::CaseInsensitive)) s = s.mid(2);
        bool ok = false;
        const int id = s.toInt(&ok);
        return ok ? id : -1;
    }
    return -1;
}

int parseFeatureIdParam(const QJsonObject& params, bool& outSpecified)
{
    outSpecified = params.contains(QStringLiteral("featureId")) || params.contains(QStringLiteral("feature"));
    if (!outSpecified) return -1;
    const QJsonValue v = params.contains(QStringLiteral("featureId"))
        ? params.value(QStringLiteral("featureId")) : params.value(QStringLiteral("feature"));
    if (v.isDouble()) return v.toInt(-1);
    if (v.isString()) {
        QString s = v.toString().trimmed();
        if (s.startsWith(QLatin1String("Feature_"), Qt::CaseInsensitive)) s = s.mid(8);
        else if (s.startsWith(QLatin1String("SURF"), Qt::CaseInsensitive)) s = s.mid(4);
        else if (s.startsWith(QLatin1Char('B'), Qt::CaseInsensitive)) s = s.mid(1);
        bool ok = false;
        const int id = s.toInt(&ok);
        return ok ? id : -1;
    }
    return -1;
}

void syncSimulatedOverlays(SheetMetalCore::SheetMetalPart& simPart,
                           const SheetMetalCore::FoldSimFrameState& frame)
{
    for (auto& fn : simPart.flangeTree) {
        const auto pit = frame.flangePlaneById.find(fn.id);
        if (pit != frame.flangePlaneById.end()) fn.localPlane = pit->second;
    }
    for (auto& bn : simPart.bendTree) {
        if (bn.edgeState == SheetMetalCore::BendEdgeState::Rip) continue;
        const auto* child = simPart.findFlangeById(bn.childFlangeId);
        const auto ppIt = frame.flangePlaneById.find(bn.parentFlangeId);
        if (!child || ppIt == frame.flangePlaneById.end()) continue;
        const double ox = child->attachOutwardParent2D.x, oy = child->attachOutwardParent2D.y;
        const double oLen = std::hypot(ox, oy);
        const double nx = (oLen > 1e-9) ? (ox / oLen) : 0.0;
        const double ny = (oLen > 1e-9) ? (oy / oLen) : 0.0;
        const Geometry::Point3 w0 = ppIt->second.toWorld3D(
            child->attachStartParent2D.x - child->parentSetbackMm * nx,
            child->attachStartParent2D.y - child->parentSetbackMm * ny);
        const Geometry::Point3 w1 = ppIt->second.toWorld3D(
            child->attachEndParent2D.x - child->parentSetbackMm * nx,
            child->attachEndParent2D.y - child->parentSetbackMm * ny);
        const Geometry::Vector3 d = w1 - w0;
        if (d.length() > 1e-6) {
            bn.bendAxisOrigin = w0;
            bn.bendAxisDir = d.normalized();
            bn.bendLineLengthMm = d.length();
        }
    }
    for (auto& stroke : simPart.etchStrokes) {
        if (stroke.pointsLocal2D.size() >= 2U) stroke.points3D.clear();
    }
}

QJsonObject executeCadSheetFoldSimRpc(const CadWorkspaceDocument& ws,
                                      const QJsonObject& params,
                                      std::uint64_t rpcRequestId,
                                      QByteArray* outPendingBinary,
                                      int* outRpcErrorCode,
                                      QString* outAppErrorCode,
                                      QString* outErrorMsg)
{
    bool specified = false;
    const int reqPartId = parsePartIdParam(params, specified);
    const auto& sm = ws.sheetMetalAssembly();
    const SheetMetalCore::SheetMetalPart* part = nullptr;
    if (specified) {
        part = (reqPartId > 0) ? sm.findPartById(reqPartId) : nullptr;
    } else if (!sm.empty()) {
        part = &sm.parts().back();
    }
    if (!part) {
        if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_SM_PART_NOT_FOUND");
        if (outRpcErrorCode) *outRpcErrorCode = specified ? kRpcInvalidParams : kRpcApplicationError;
        if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_SM_PART_NOT_FOUND: Sheet metal partId %1 not found.").arg(reqPartId);
        return {};
    }

    double rawProg = 1.0;
    if (params.contains(QStringLiteral("progress01"))) {
        const QJsonValue pv = params.value(QStringLiteral("progress01"));
        if (!pv.isDouble()) {
            if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_SM_INVALID_PARAM");
            if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
            if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_SM_INVALID_PARAM: cad.sheet_fold_sim requires numeric progress01.");
            return {};
        }
        rawProg = pv.toDouble(std::numeric_limits<double>::quiet_NaN());
    }
    if (!std::isfinite(rawProg)) {
        if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_SM_INVALID_PARAM");
        if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
        if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_SM_INVALID_PARAM: cad.sheet_fold_sim requires finite progress01.");
        return {};
    }
    auto pType = SheetMetalCore::PunchProfileType::Gooseneck;
    if (params.contains(QStringLiteral("punchType"))) {
        const QJsonValue ptVal = params.value(QStringLiteral("punchType"));
        const QString pStr = ptVal.isString() ? ptVal.toString().trimmed() : QString();
        if (pStr.compare(QLatin1String("Straight"), Qt::CaseInsensitive) == 0) {
            pType = SheetMetalCore::PunchProfileType::Straight;
        } else if (pStr.compare(QLatin1String("Gooseneck"), Qt::CaseInsensitive) == 0) {
            pType = SheetMetalCore::PunchProfileType::Gooseneck;
        } else {
            if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_SM_INVALID_PARAM");
            if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
            if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_SM_INVALID_PARAM: punchType must be 'Gooseneck' or 'Straight'.");
            return {};
        }
    }
    const double prog = std::clamp(rawProg, 0.0, 1.0);
    const bool wantTcms = params.value(QStringLiteral("returnSceneTcms")).toBool(false);
    const auto frame = SheetMetalCore::FoldSimulationEngine::simulateGlobalProgress(*part, prog, wantTcms);
    if (!frame.valid) {
        if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_SM_FOLD_SIM_FAILED");
        if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
        if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_SM_FOLD_SIM_FAILED: Failed to evaluate fold simulation pose.");
        return {};
    }

    QJsonObject anglesObj;
    for (const auto& kv : frame.bendAngleDegById) {
        anglesObj[QString::number(kv.first)] = r4(kv.second);
    }

    QJsonObject out{
        {QStringLiteral("ok"), true},
        {QStringLiteral("partId"), part->id},
        {QStringLiteral("handle"), QStringLiteral("SM%1").arg(part->id)},
        {QStringLiteral("progress01"), r4(frame.progress01)},
        {QStringLiteral("advisoryOnly"), frame.advisoryOnly},
        {QStringLiteral("advisoryLabel"), frame.advisoryLabel},
        {QStringLiteral("bboxHeightZMm"), r4(frame.bboxHeightZMm)},
        {QStringLiteral("bboxMinMm"), QJsonArray{r4(frame.minX), r4(frame.minY), r4(frame.minZ)}},
        {QStringLiteral("bboxMaxMm"), QJsonArray{r4(frame.maxX), r4(frame.maxY), r4(frame.maxZ)}},
        {QStringLiteral("bendAnglesDeg"), anglesObj},
        {QStringLiteral("hasBinaryAttachment"), false}
    };

    if (params.value(QStringLiteral("checkPunchCollision")).toBool(false)) {
        const auto col = SheetMetalCore::FoldSimulationEngine::checkSequentialPunchCollisions(*part, pType);
        QJsonArray stepsArr;
        for (const auto& st : col.steps) {
            stepsArr.append(QJsonObject{
                {QStringLiteral("sequenceOrder"), st.sequenceOrder}, {QStringLiteral("bendId"), st.bendId},
                {QStringLiteral("collisionProgress01"), r4(st.collisionProgress01)},
                {QStringLiteral("collisionBendAngleDeg"), r4(st.collisionBendAngleDeg)},
                {QStringLiteral("minClearanceMm"), r4(st.minClearanceMm)},
                {QStringLiteral("hasCollision"), st.hasCollision},
                {QStringLiteral("warningCode"), st.warningCode}, {QStringLiteral("message"), st.message}
            });
        }
        out[QStringLiteral("collisionReport")] = QJsonObject{
            {QStringLiteral("valid"), col.valid}, {QStringLiteral("advisoryOnly"), col.advisoryOnly},
            {QStringLiteral("advisoryLabel"), col.advisoryLabel},
            {QStringLiteral("punchType"), pType == SheetMetalCore::PunchProfileType::Straight
                ? QStringLiteral("Straight") : QStringLiteral("Gooseneck")},
            {QStringLiteral("hasCollision"), col.hasCollision},
            {QStringLiteral("globalMinClearanceMm"), r4(col.globalMinClearanceMm)},
            {QStringLiteral("warningCode"), col.warningCode}, {QStringLiteral("steps"), stepsArr}
        };
    }

    if (wantTcms && outPendingBinary != nullptr && !frame.previewShape.IsNull()) {
        CadWorkspaceDocument simWs;
        SheetMetalCore::SheetMetalPart simPart = *part;
        simPart.foldedShape = frame.previewShape;
        syncSimulatedOverlays(simPart, frame);
        simWs.sheetMetalAssembly().addPart(std::move(simPart));

        TessellateSceneOptions topts;
        const double linDefl = params.value(QStringLiteral("linearDeflectionMm")).toDouble(0.15);
        const double angDefl = params.value(QStringLiteral("angularDeflectionRad")).toDouble(0.25);
        topts.linearDeflectionMm = std::isfinite(linDefl) ? linDefl : 0.15;
        topts.angularDeflectionRad = std::isfinite(angDefl) ? angDefl : 0.25;
        topts.includeCadBRep = true;
        topts.includeGhostPreview = false;
        topts.includeSketches = false;
        topts.includeDatums = false;
        topts.includeStlLod = false;
        topts.rpcRequestId = rpcRequestId;
        const auto tres = WebSceneTessellator::tessellate(simWs, topts, nullptr);
        if (tres.ok) {
            *outPendingBinary = tres.tcmsBytes;
            out[QStringLiteral("hasBinaryAttachment")] = true;
            out[QStringLiteral("rpcRequestId")] = static_cast<qint64>(rpcRequestId);
            out[QStringLiteral("tcmsSummary")] = QJsonObject{
                {QStringLiteral("byteLength"), tres.tcmsBytes.size()},
                {QStringLiteral("entityCount"), static_cast<qint64>(tres.entityCount)},
                {QStringLiteral("brepTriangleCount"), static_cast<qint64>(tres.brepTriangleCount)},
                {QStringLiteral("brepSegmentCount"), static_cast<qint64>(tres.brepSegmentCount)}
            };
        }
    }
    return out;
}

QJsonObject executeCadSurfaceGetCageRpc(const CadWorkspaceDocument& ws,
                                        const QJsonObject& params,
                                        int* outRpcErrorCode,
                                        QString* outAppErrorCode,
                                        QString* outErrorMsg)
{
    bool specified = false;
    const int reqId = parseFeatureIdParam(params, specified);
    const auto& doc = ws.partDocument();
    const Model::SubDSurfaceFeature* sf = nullptr;
    if (specified) {
        if (reqId > 0) {
            sf = dynamic_cast<const Model::SubDSurfaceFeature*>(doc.feature(reqId));
            if (!sf) {
                if (const auto* b = doc.bodyRegistry().findBody(reqId)) {
                    sf = dynamic_cast<const Model::SubDSurfaceFeature*>(doc.feature(b->sourceFeatureId));
                }
            }
            if (sf && (sf->isSuppressed() || doc.isFeatureRolledBack(sf->id()))) sf = nullptr;
        }
    } else {
        const auto feats = doc.features();
        for (auto it = feats.rbegin(); it != feats.rend(); ++it) {
            if (const auto* cand = dynamic_cast<const Model::SubDSurfaceFeature*>(*it)) {
                if (!cand->isSuppressed() && !doc.isFeatureRolledBack(cand->id())) { sf = cand; break; }
            }
        }
    }
    if (!sf) {
        if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_SURFACE_FEATURE_NOT_FOUND");
        if (outRpcErrorCode) *outRpcErrorCode = specified ? kRpcInvalidParams : kRpcApplicationError;
        if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_SURFACE_FEATURE_NOT_FOUND: SubDSurfaceFeature %1 not found.").arg(reqId);
        return {};
    }

    const bool useActiveLod = params.value(QStringLiteral("useActiveLod")).toBool(true);
    const auto& lodOpt = sf->wave2Ext().multiResLod;
    const int requestedLvl = (useActiveLod && lodOpt.has_value()) ? lodOpt->activeEditLevel : 0;
    int activeLvl = 0;
    SubDCore::SubDCage cage = sf->evaluatedBaseCage();
    if (requestedLvl > 0 && lodOpt.has_value()) {
        SubDCore::MultiResLodHierarchy lodCopy = *lodOpt;
        lodCopy.baseCage = cage;
        const auto rec = SubDCore::SubDMultiResLod::reconstructLevel(lodCopy, requestedLvl);
        if (rec.ok && !rec.cage.empty()) {
            cage = rec.cage;
            activeLvl = requestedLvl;
        }
    }

    QJsonArray vertsArr, facesArr, regionsArr, creasesArr, pinsArr;
    for (const auto& v : cage.vertices()) vertsArr.append(QJsonArray{r4(v.x()), r4(v.y()), r4(v.z())});
    int quadCount = 0;
    for (size_t fi = 0; fi < cage.faceCount(); ++fi) {
        QJsonArray fa;
        for (int vi : cage.faces()[fi]) fa.append(vi);
        if (cage.faces()[fi].size() == 4ULL) ++quadCount;
        facesArr.append(fa);
        regionsArr.append(SubDCore::SubDCage::unpackUserRegion(cage.faceBoundaryGroup(static_cast<int>(fi))));
    }
    std::vector<std::pair<uint64_t, double>> creases(cage.edgeCreases().begin(), cage.edgeCreases().end());
    std::sort(creases.begin(), creases.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& kv : creases) {
        if (kv.second <= 1e-6) continue;
        const auto ep = SubDCore::SubDCage::unpackEdgeKey(kv.first);
        creasesArr.append(QJsonArray{ep.first, ep.second, r4(kv.second)});
    }
    std::vector<int> pins(cage.pinnedVertices().begin(), cage.pinnedVertices().end());
    std::sort(pins.begin(), pins.end());
    for (int vi : pins) pinsArr.append(vi);

    QJsonObject out{
        {QStringLiteral("ok"), true}, {QStringLiteral("featureId"), sf->id()}, {QStringLiteral("name"), sf->name()},
        {QStringLiteral("activeEditLevel"), activeLvl}, {QStringLiteral("quadCount"), quadCount},
        {QStringLiteral("vertexCount"), static_cast<int>(cage.vertexCount())},
        {QStringLiteral("vertices"), vertsArr}, {QStringLiteral("faces"), facesArr},
        {QStringLiteral("edgeCreases"), creasesArr}, {QStringLiteral("pinnedVertices"), pinsArr},
        {QStringLiteral("faceRegions"), regionsArr}
    };
    if (sf->symmetryPlane().has_value()) {
        const auto& sp = *sf->symmetryPlane();
        out[QStringLiteral("symmetryPlane")] = QJsonObject{
            {QStringLiteral("origin"), QJsonArray{r4(sp.origin.x()), r4(sp.origin.y()), r4(sp.origin.z())}},
            {QStringLiteral("normal"), QJsonArray{r4(sp.normal.x()), r4(sp.normal.y()), r4(sp.normal.z())}},
            {QStringLiteral("mode"), sp.mode == SubDCore::SymmetryMode::InternalSymmetry
                ? QStringLiteral("InternalSymmetry") : QStringLiteral("MirrorDuplicate")},
            {QStringLiteral("weldToleranceMm"), r4(sp.weldToleranceMm)}
        };
    }

    if (params.value(QStringLiteral("includeDeviationMap")).toBool(false)) {
        const QString rawPreset = params.value(QStringLiteral("syntheticPreset")).toString().trimmed();
        const bool hasRealScan = ws.rawScanMesh() && !ws.rawScanMesh()->empty();
        const bool hasExplicitPreset = !rawPreset.isEmpty();
        std::shared_ptr<const Scan::ScanBvh> bvh;
        if (hasRealScan || hasExplicitPreset) {
            Model::ParamBag bvhBag;
            if (hasExplicitPreset) {
                QString preset = rawPreset;
                if (preset.compare(QLatin1String("Cylindrical"), Qt::CaseInsensitive) == 0) {
                    preset = QStringLiteral("CylindricalFairing");
                }
                bvhBag.setString(QStringLiteral("syntheticPreset"), preset);
            }
            if (params.contains(QStringLiteral("sizeXMm"))) bvhBag.setLength(QStringLiteral("sizeXMm"), params.value(QStringLiteral("sizeXMm")).toDouble(240.0));
            if (params.contains(QStringLiteral("sizeYMm"))) bvhBag.setLength(QStringLiteral("sizeYMm"), params.value(QStringLiteral("sizeYMm")).toDouble(180.0));
            if (params.contains(QStringLiteral("bulgeMm"))) bvhBag.setLength(QStringLiteral("bulgeMm"), params.value(QStringLiteral("bulgeMm")).toDouble(22.0));
            bvh = buildOrFetchSurfaceTargetBvh(ws, bvhBag);
        }
        const auto frames = bvh ? SubDCore::SubDMultiResLod::computeVertexLocalFrames(cage) : std::vector<SubDCore::DarbouxFrame>{};

        QJsonArray devArr;
        std::vector<double> absDists;
        absDists.reserve(cage.vertexCount());
        double sumSq = 0.0, maxD = 0.0;
        for (size_t vi = 0; vi < cage.vertexCount(); ++vi) {
            double sdev = 0.0;
            if (bvh) {
                Scan::ClosestPointHit hit;
                if (bvh->closestPoint(cage.vertices()[vi], hit) && std::isfinite(hit.distance)) {
                    const Eigen::Vector3d refN = (hit.normal.squaredNorm() > 1e-12) ? hit.normal : frames[vi].n;
                    const double sign = ((cage.vertices()[vi] - hit.position).dot(refN) >= 0.0) ? 1.0 : -1.0;
                    sdev = sign * std::abs(hit.distance);
                }
            }
            devArr.append(r4(sdev));
            const double ad = std::abs(sdev);
            absDists.push_back(ad);
            sumSq += ad * ad;
            maxD = std::max(maxD, ad);
        }
        double rms = 0.0, p95 = 0.0, p99 = 0.0;
        if (!absDists.empty()) {
            std::sort(absDists.begin(), absDists.end());
            const int n = static_cast<int>(absDists.size());
            rms = std::sqrt(sumSq / static_cast<double>(n));
            p95 = absDists[static_cast<size_t>(std::min(n - 1, static_cast<int>(0.95 * (n - 1))))];
            p99 = absDists[static_cast<size_t>(std::min(n - 1, static_cast<int>(0.99 * (n - 1))))];
        }
        out[QStringLiteral("hasTargetScan")] = (bvh != nullptr);
        out[QStringLiteral("vertexDeviationsMm")] = devArr;
        out[QStringLiteral("deviationStats")] = QJsonObject{
            {QStringLiteral("rmsMm"), r4(rms)}, {QStringLiteral("p95Mm"), r4(p95)},
            {QStringLiteral("p99Mm"), r4(p99)}, {QStringLiteral("maxMm"), r4(maxD)}
        };
    }
    return out;
}

} // namespace

QJsonObject dispatchSandboxWebP4Rpc(const CadWorkspaceDocument& ws,
                                    const QString& method,
                                    const QJsonObject& params,
                                    std::uint64_t rpcRequestId,
                                    QByteArray* outPendingBinary,
                                    int* outRpcErrorCode,
                                    QString* outAppErrorCode,
                                    QString* outErrorMsg)
{
    if (method == QLatin1String("cad.sheet_fold_sim")) {
        return executeCadSheetFoldSimRpc(
            ws, params, rpcRequestId, outPendingBinary, outRpcErrorCode, outAppErrorCode, outErrorMsg);
    }
    return executeCadSurfaceGetCageRpc(ws, params, outRpcErrorCode, outAppErrorCode, outErrorMsg);
}

} // namespace TubeCAD::Workspace::detail
