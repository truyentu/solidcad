// libs/TubeCAD.Workspace/src/WorkspaceSurfaceInteractiveOps.cpp
// Layer 2 Web-P4 interactive Sub-D cage editing domain op (surface.subd_cage_edit, ZERO VTK/QtGui).
#include "WorkspaceSurfaceInteractiveOps.h"
#include "WorkspaceSurfaceDomainOps.h"

#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SubDCore/SubDMultiResLod.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>
#include <utility>
#include <vector>

namespace TubeCAD::Workspace::detail {

namespace {

Model::SubDSurfaceFeature* resolveExactOrLatestSubD(Model::PartDocument& doc,
                                                    const Model::ParamBag& bag,
                                                    QString* errorOut)
{
    auto isActive = [&doc](const Model::SubDSurfaceFeature* sf) {
        return sf && !sf->isSuppressed() && !doc.isFeatureRolledBack(sf->id());
    };
    if (bag.contains(QStringLiteral("featureId"))) {
        const int fid = parseSurfaceFeatureId(bag, QStringLiteral("featureId"));
        if (fid > 0) {
            if (auto* sf = dynamic_cast<Model::SubDSurfaceFeature*>(doc.feature(fid)); isActive(sf)) return sf;
            if (const auto* b = doc.bodyRegistry().findBody(fid)) {
                if (auto* sf = dynamic_cast<Model::SubDSurfaceFeature*>(doc.feature(b->sourceFeatureId)); isActive(sf)) return sf;
            }
        }
        if (errorOut) *errorOut = QStringLiteral("ERR_SURFACE_FEATURE_NOT_FOUND: SubDSurfaceFeature %1 not found.").arg(fid);
        return nullptr;
    }
    const auto feats = doc.features();
    for (auto it = feats.rbegin(); it != feats.rend(); ++it) {
        if (auto* sf = dynamic_cast<Model::SubDSurfaceFeature*>(*it); isActive(sf)) return sf;
    }
    if (errorOut) *errorOut = QStringLiteral("ERR_SURFACE_FEATURE_NOT_FOUND: No SubDSurfaceFeature in workspace.");
    return nullptr;
}

void clearTopologyBoundWave2State(Model::SubDSurfaceFeature& sf)
{
    if (!sf.wave2Ext().hasAnyWave2Data()) return;
    auto w2 = sf.wave2Ext();
    w2.multiResLod.reset();
    w2.dimensionConstraints.clear();
    w2.dimensionsEnabled = false;
    w2.powerShellEnabled = false;
    w2.powerShellOptions.reset();
    sf.setWave2Ext(w2);
}

bool recomputeAndVerifySubD(Model::PartDocument& doc, Model::SubDSurfaceFeature& sf, QString* errorOut)
{
    doc.markDirty(sf.id());
    doc.recompute();
    if (!sf.isValid()) {
        if (errorOut) {
            const QString code = sf.diagnosticCode().isEmpty()
                ? QStringLiteral("ERR_SUBD_INVALID_EDIT") : sf.diagnosticCode();
            *errorOut = code + QStringLiteral(": ") + sf.errorMessage();
        }
        return false;
    }
    return true;
}

bool parseVertexDeltasJson(const QString& jsonStr,
                           std::vector<std::pair<int, Eigen::Vector3d>>& outDeltas,
                           QString* errorOut)
{
    outDeltas.clear();
    const QJsonDocument jdoc = QJsonDocument::fromJson(jsonStr.toUtf8());
    if (!jdoc.isArray() || jdoc.array().isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("ERR_SUBD_INVALID_EDIT: vertexDeltasJson must be a non-empty JSON array.");
        return false;
    }
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (const QJsonValue& item : jdoc.array()) {
        double idxD = nan, dx = nan, dy = nan, dz = nan;
        if (item.isArray()) {
            const auto a = item.toArray();
            if (a.size() >= 4 && a[0].isDouble()) {
                idxD = a[0].toDouble(nan);
                dx = a[1].toDouble(nan); dy = a[2].toDouble(nan); dz = a[3].toDouble(nan);
            }
        } else if (item.isObject()) {
            const auto o = item.toObject();
            const QJsonValue iv = o.contains(QStringLiteral("index")) ? o.value(QStringLiteral("index")) : o.value(QStringLiteral("vertexIndex"));
            if (iv.isDouble()) idxD = iv.toDouble(nan);
            const auto dArr = o.value(QStringLiteral("delta")).toArray();
            if (dArr.size() >= 3) {
                dx = dArr[0].toDouble(nan); dy = dArr[1].toDouble(nan); dz = dArr[2].toDouble(nan);
            } else {
                dx = o.value(QStringLiteral("dx")).toDouble(nan);
                dy = o.value(QStringLiteral("dy")).toDouble(nan);
                dz = o.value(QStringLiteral("dz")).toDouble(nan);
            }
        }
        if (!std::isfinite(idxD) || std::floor(idxD) != idxD ||
            !std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(dz)) {
            if (errorOut) *errorOut = QStringLiteral("ERR_SUBD_INVALID_EDIT: Invalid or non-finite entry in vertexDeltasJson.");
            return false;
        }
        outDeltas.emplace_back(static_cast<int>(idxD), Eigen::Vector3d(dx, dy, dz));
    }
    return true;
}

bool validateIndexRange(const std::vector<int>& indices, size_t limit, const char* errCode, QString* errorOut)
{
    if (indices.empty()) {
        if (errorOut) *errorOut = QStringLiteral("%1: Empty index list.").arg(QLatin1String(errCode));
        return false;
    }
    for (int idx : indices) {
        if (idx < 0 || static_cast<size_t>(idx) >= limit) {
            if (errorOut) *errorOut = QStringLiteral("%1: Index %2 out of bounds [0, %3).").arg(QLatin1String(errCode)).arg(idx).arg(limit);
            return false;
        }
    }
    return true;
}

bool applyMoveDeltas(SubDCore::SubDCage& cage,
                     const std::vector<std::pair<int, Eigen::Vector3d>>& deltas,
                     const std::optional<SubDCore::SymmetryPlaneSpec>& symOpt,
                     QString* errorOut)
{
    const size_t nV = cage.vertexCount();
    const std::vector<Eigen::Vector3d> prevVerts = cage.vertices();
    std::unordered_set<int> movedSet;
    std::vector<int> movedList;
    for (const auto& [vi, d] : deltas) {
        if (vi < 0 || static_cast<size_t>(vi) >= nV) {
            if (errorOut) *errorOut = QStringLiteral("ERR_SUBD_INVALID_VERTEX_INDEX: Vertex index %1 out of range [0, %2).").arg(vi).arg(nV);
            return false;
        }
        cage.vertices()[static_cast<size_t>(vi)] += d;
        if (movedSet.insert(vi).second) movedList.push_back(vi);
    }

    if (symOpt.has_value()) {
        const auto& spec = *symOpt;
        const Eigen::Vector3d nSym = SubDCore::SubDSymmetryOps::unitNormal(spec);
        if (spec.mode == SubDCore::SymmetryMode::InternalSymmetry) {
            const double pairTolSq = std::pow(std::max(spec.weldToleranceMm * 12.0, 6.0), 2.0);
            const double minSideSep = std::max(spec.weldToleranceMm + 0.05, 0.1);
            for (int vi : movedList) {
                const double dOld = SubDCore::SubDSymmetryOps::signedDistanceToPlane(prevVerts[static_cast<size_t>(vi)], spec);
                int bestJ = -1;
                if (std::abs(dOld) > 1e-6) {
                    const Eigen::Vector3d refOld = SubDCore::SubDSymmetryOps::reflectPoint(prevVerts[static_cast<size_t>(vi)], spec);
                    double bestD2 = pairTolSq;
                    for (size_t j = 0; j < nV; ++j) {
                        if (static_cast<int>(j) == vi) continue;
                        const double dOther = SubDCore::SubDSymmetryOps::signedDistanceToPlane(prevVerts[j], spec);
                        if (dOld * dOther >= 0.0) continue;
                        const double d2 = (prevVerts[j] - refOld).squaredNorm();
                        if (d2 < bestD2) { bestD2 = d2; bestJ = static_cast<int>(j); }
                    }
                }
                if (bestJ >= 0) {
                    if (spec.softClampCenterline) {
                        const double dCand = SubDCore::SubDSymmetryOps::signedDistanceToPlane(cage.vertices()[static_cast<size_t>(vi)], spec);
                        if ((dOld > 0.0 && dCand < minSideSep) || (dOld < 0.0 && dCand > -minSideSep)) {
                            const double sgn = (dOld > 0.0) ? 1.0 : -1.0;
                            cage.vertices()[static_cast<size_t>(vi)] =
                                SubDCore::SubDSymmetryOps::projectOntoPlane(cage.vertices()[static_cast<size_t>(vi)], spec) +
                                nSym * (sgn * minSideSep);
                        }
                    }
                    if (!movedSet.count(bestJ)) {
                        cage.vertices()[static_cast<size_t>(bestJ)] = SubDCore::SubDSymmetryOps::reflectPoint(
                            cage.vertices()[static_cast<size_t>(vi)], spec);
                    }
                } else if (spec.softClampCenterline) {
                    const bool isCtr = std::abs(dOld) <= spec.weldToleranceMm;
                    cage.vertices()[static_cast<size_t>(vi)] = SubDCore::SubDSymmetryOps::clampDragAcrossPlane(
                        prevVerts[static_cast<size_t>(vi)], cage.vertices()[static_cast<size_t>(vi)], spec, isCtr);
                }
            }
        } else if (spec.softClampCenterline) {
            for (int vi : movedList) {
                const double dOld = SubDCore::SubDSymmetryOps::signedDistanceToPlane(prevVerts[static_cast<size_t>(vi)], spec);
                const bool isCtr = std::abs(dOld) <= spec.weldToleranceMm;
                cage.vertices()[static_cast<size_t>(vi)] = SubDCore::SubDSymmetryOps::clampDragAcrossPlane(
                    prevVerts[static_cast<size_t>(vi)], cage.vertices()[static_cast<size_t>(vi)], spec, isCtr);
            }
        }
    }

    SubDCore::CageTopologyStats stats{};
    std::string topoErr;
    if (!cage.validate(stats, &topoErr)) {
        if (errorOut) *errorOut = QStringLiteral("ERR_SUBD_INVALID_EDIT: ") + QString::fromStdString(topoErr);
        return false;
    }
    const auto selfChk = SubDCore::SubDTopologyOps::checkSelfIntersection(cage, &prevVerts);
    if (!selfChk.ok) {
        if (errorOut) {
            const QString code = selfChk.diagnosticCode.empty()
                ? QStringLiteral("ERR_SUBD_SELF_INTERSECT")
                : QString::fromStdString(selfChk.diagnosticCode);
            const QString msg = QString::fromStdString(selfChk.errorMessage);
            *errorOut = msg.startsWith(code) ? msg : (code + QStringLiteral(": ") + msg);
        }
        return false;
    }
    return true;
}

} // namespace

bool executeSurfaceInteractiveDomainOp(CadWorkspaceDocument& ws,
                                       const QString& domainTypeId,
                                       const QString& /*name*/,
                                       Model::ParamBag& bag,
                                       std::vector<int>& /*outCreatedPartFeatureIds*/,
                                       QString* errorOut,
                                       bool& outHandled)
{
    if (domainTypeId != QLatin1String("surface.subd_cage_edit")) {
        outHandled = false;
        return false;
    }
    outHandled = true;

    auto& doc = ws.partDocument();
    auto* sf = resolveExactOrLatestSubD(doc, bag, errorOut);
    if (!sf) return false;

    const QString action = bag.stringOr(QStringLiteral("action")).trimmed();

    if (action.compare(QLatin1String("MoveVertices"), Qt::CaseInsensitive) == 0) {
        std::vector<std::pair<int, Eigen::Vector3d>> deltas;
        if (!parseVertexDeltasJson(bag.stringOr(QStringLiteral("vertexDeltasJson")), deltas, errorOut)) return false;

        const bool useActiveLod = bag.boolOr(QStringLiteral("useActiveLod"), true);
        const auto& lodOpt = sf->wave2Ext().multiResLod;
        if (useActiveLod && lodOpt.has_value() && lodOpt->activeEditLevel > 0) {
            SubDCore::MultiResLodHierarchy lod = *lodOpt;
            lod.baseCage = sf->evaluatedBaseCage();
            const auto rec = SubDCore::SubDMultiResLod::reconstructLevel(lod, lod.activeEditLevel);
            if (!rec.ok) {
                if (errorOut) *errorOut = QString::fromStdString(rec.diagnosticCode + ": " + rec.errorMessage);
                return false;
            }
            SubDCore::SubDCage workCage = rec.cage;
            if (!applyMoveDeltas(workCage, deltas, sf->symmetryPlane(), errorOut)) return false;
            const auto enc = SubDCore::SubDMultiResLod::encodeDetailsFromWorld(lod, lod.activeEditLevel, workCage);
            if (!enc.ok) {
                if (errorOut) *errorOut = QString::fromStdString(enc.diagnosticCode + ": " + enc.errorMessage);
                return false;
            }
            sf->setMultiResLod(lod);
            return recomputeAndVerifySubD(doc, *sf, errorOut);
        }

        SubDCore::SubDCage workCage = sf->cage();
        if (!applyMoveDeltas(workCage, deltas, sf->symmetryPlane(), errorOut)) return false;
        sf->setCage(workCage);
        return recomputeAndVerifySubD(doc, *sf, errorOut);
    }

    if (action.compare(QLatin1String("PinVertices"), Qt::CaseInsensitive) == 0 ||
        action.compare(QLatin1String("UnpinVertices"), Qt::CaseInsensitive) == 0) {
        const bool pin = action.compare(QLatin1String("PinVertices"), Qt::CaseInsensitive) == 0;
        const std::vector<int> vIds = bag.objectListOr(QStringLiteral("vertexIndices"));
        SubDCore::SubDCage workCage = sf->cage();
        if (!validateIndexRange(vIds, workCage.vertexCount(), "ERR_SUBD_INVALID_VERTEX_INDEX", errorOut)) return false;
        for (int vi : vIds) workCage.setVertexPinned(vi, pin);
        sf->setCage(workCage);
        doc.markDirty(sf->id());
        return true;
    }

    if (action.compare(QLatin1String("SetFaceRegion"), Qt::CaseInsensitive) == 0) {
        const std::vector<int> fIds = bag.objectListOr(QStringLiteral("faceIndices"));
        const int regId = bag.intOr(QStringLiteral("regionId"), 0);
        if (regId < 0 || regId > 0xFFFF) {
            if (errorOut) *errorOut = QStringLiteral("ERR_SUBD_INVALID_EDIT: regionId must be in [0, 65535].");
            return false;
        }
        SubDCore::SubDCage workCage = sf->cage();
        if (!validateIndexRange(fIds, workCage.faceCount(), "ERR_SUBD_INVALID_FACE_INDEX", errorOut)) return false;
        for (int fi : fIds) {
            const int skin = SubDCore::SubDCage::unpackSkinLayer(workCage.faceBoundaryGroup(fi));
            const int effSkin = (skin == SubDCore::SubDCage::kSkinNone) ? SubDCore::SubDCage::kSkinOuter : skin;
            workCage.setFaceBoundaryGroup(fi, SubDCore::SubDCage::packFaceGroup(effSkin, regId));
        }
        sf->setCage(workCage);
        doc.markDirty(sf->id());
        return true;
    }

    if (action.compare(QLatin1String("ExtrudeFaces"), Qt::CaseInsensitive) == 0 ||
        action.compare(QLatin1String("Subdivide"), Qt::CaseInsensitive) == 0 ||
        action.compare(QLatin1String("DeleteFaces"), Qt::CaseInsensitive) == 0) {
        SubDCore::SubDCage workCage = sf->cage();
        std::vector<int> fIds = bag.objectListOr(QStringLiteral("faceIndices"));
        if (action.compare(QLatin1String("Subdivide"), Qt::CaseInsensitive) == 0 && fIds.empty()) {
            for (int fi = 0; fi < static_cast<int>(workCage.faceCount()); ++fi) fIds.push_back(fi);
        }
        if (!validateIndexRange(fIds, workCage.faceCount(), "ERR_SUBD_INVALID_FACE_INDEX", errorOut)) return false;

        SubDCore::TopoOpResult res;
        if (action.compare(QLatin1String("ExtrudeFaces"), Qt::CaseInsensitive) == 0) {
            SubDCore::ExtrudeOptions eo;
            eo.distanceMm = bag.lengthOr(QStringLiteral("extrudeDistanceMm"), 10.0);
            eo.scaleFactor = bag.lengthOr(QStringLiteral("scaleFactor"), 1.0);
            eo.segments = std::clamp(bag.intOr(QStringLiteral("segments"), 1), 1, 8);
            if (!std::isfinite(eo.distanceMm) || !std::isfinite(eo.scaleFactor) || eo.scaleFactor <= 1e-4) {
                if (errorOut) *errorOut = QStringLiteral("ERR_SUBD_INVALID_EDIT: ExtrudeFaces requires finite distanceMm and scaleFactor > 0.");
                return false;
            }
            res = SubDCore::SubDTopologyOps::extrudeFaces(workCage, fIds, eo);
        } else if (action.compare(QLatin1String("Subdivide"), Qt::CaseInsensitive) == 0) {
            res = SubDCore::SubDTopologyOps::subdivideSelection(workCage, fIds);
        } else {
            SubDCore::CageSelectionSet sel;
            sel.faces = fIds;
            res = SubDCore::SubDTopologyOps::deleteSelection(workCage, sel);
        }
        if (!res.ok) {
            const QString code = res.diagnosticCode.empty()
                ? QStringLiteral("ERR_SUBD_TOPOLOGY_EDIT") : QString::fromStdString(res.diagnosticCode);
            if (errorOut) *errorOut = code + QStringLiteral(": ") + QString::fromStdString(res.errorMessage);
            return false;
        }
        SubDCore::CageTopologyStats postStats{};
        std::string postErr;
        if (!workCage.validate(postStats, &postErr)) {
            if (errorOut) *errorOut = QStringLiteral("ERR_SUBD_TOPOLOGY_EDIT: ") + QString::fromStdString(postErr);
            return false;
        }
        const auto selfChk = SubDCore::SubDTopologyOps::checkSelfIntersection(workCage);
        if (!selfChk.ok) {
            const QString code = selfChk.diagnosticCode.empty()
                ? QStringLiteral("ERR_SUBD_SELF_INTERSECT") : QString::fromStdString(selfChk.diagnosticCode);
            const QString msg = QString::fromStdString(selfChk.errorMessage);
            if (errorOut) *errorOut = msg.startsWith(code) ? msg : (code + QStringLiteral(": ") + msg);
            return false;
        }
        clearTopologyBoundWave2State(*sf);
        sf->setCage(workCage);
        return recomputeAndVerifySubD(doc, *sf, errorOut);
    }

    if (errorOut) *errorOut = QStringLiteral("ERR_SUBD_INVALID_ACTION: Unsupported surface.subd_cage_edit action '%1'.").arg(action);
    return false;
}

} // namespace TubeCAD::Workspace::detail
