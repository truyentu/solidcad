// libs/TubeCAD.Workspace/src/TubeCenterlineGraphExporter.cpp
// Layer 2 deterministic 1D Beam centerline_graph JSON exporter for TubeFrameAssembly (Phase P0-1, ZERO VTK/QtGui).
#include <TubeCAD/Workspace/TubeCenterlineGraphExporter.h>

#include <TubeCAD/TubeCore/TubeNotchEngine.h>

#include <QJsonArray>
#include <QString>

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace TubeCAD::Workspace {

namespace {

QJsonArray vec3Json(const Eigen::Vector3d& v)
{
    return QJsonArray{
        std::round(v.x() * 1e4) / 1e4,
        std::round(v.y() * 1e4) / 1e4,
        std::round(v.z() * 1e4) / 1e4
    };
}

QString roleKeyString(TubeCore::TubeRole role)
{
    switch (role) {
    case TubeCore::TubeRole::MainHoop:    return QStringLiteral("MainHoop");
    case TubeCore::TubeRole::APillarHalo: return QStringLiteral("APillarHalo");
    case TubeCore::TubeRole::DoorBar:     return QStringLiteral("DoorBar");
    case TubeCore::TubeRole::CrossBar:    return QStringLiteral("CrossBar");
    case TubeCore::TubeRole::GussetBrace: return QStringLiteral("GussetBrace");
    case TubeCore::TubeRole::Custom:      return QStringLiteral("Custom");
    }
    return QStringLiteral("Custom");
}

QString profileKeyString(TubeCore::TubeSectionProfile p)
{
    switch (p) {
    case TubeCore::TubeSectionProfile::SquareShs:      return QStringLiteral("SHS");
    case TubeCore::TubeSectionProfile::RectangularRhs: return QStringLiteral("RHS");
    case TubeCore::TubeSectionProfile::RoundChs:       return QStringLiteral("Round");
    }
    return QStringLiteral("Round");
}

QString alignmentKeyString(TubeCore::ProfileAlignment a)
{
    switch (a) {
    case TubeCore::ProfileAlignment::TopFlush:    return QStringLiteral("TopFlush");
    case TubeCore::ProfileAlignment::BottomFlush: return QStringLiteral("BottomFlush");
    case TubeCore::ProfileAlignment::LeftFlush:   return QStringLiteral("LeftFlush");
    case TubeCore::ProfileAlignment::RightFlush:  return QStringLiteral("RightFlush");
    case TubeCore::ProfileAlignment::Center:      return QStringLiteral("Center");
    }
    return QStringLiteral("Center");
}

QString notchModeKeyString(TubeCore::NotchJointMode m)
{
    switch (m) {
    case TubeCore::NotchJointMode::CopeLaserOd: return QStringLiteral("CopeLaserOd");
    case TubeCore::NotchJointMode::Miter:       return QStringLiteral("Miter");
    case TubeCore::NotchJointMode::CopeLaserId: return QStringLiteral("CopeLaserId");
    }
    return QStringLiteral("CopeLaserId");
}

struct JunctionCluster {
    QString nodeId;
    Eigen::Vector3d positionMm = Eigen::Vector3d::Zero();
    std::vector<int> memberIds;
    int hitCount = 1;
    double intersectionAngleDeg = 0.0;
    double centerlineDistanceMm = 0.0;
};

void appendUniqueId(std::vector<int>& ids, int id)
{
    if (std::find(ids.begin(), ids.end(), id) == ids.end()) {
        ids.push_back(id);
    }
}

} // namespace

QJsonObject TubeCenterlineGraphExporter::exportGraph(const CadWorkspaceDocument& ws,
                                                     double junctionSearchPadMm)
{
    return exportAssemblyGraph(ws.tubeAssembly(), ws.hiddenTubeMemberIds(), junctionSearchPadMm);
}

QJsonObject TubeCenterlineGraphExporter::exportAssemblyGraph(const TubeCore::TubeFrameAssembly& assembly,
                                                             const std::vector<int>& hiddenMemberIds,
                                                             double junctionSearchPadMm)
{
    std::vector<const TubeCore::TubeFrameMember*> visible;
    for (const auto& m : assembly.members()) {
        if (std::find(hiddenMemberIds.begin(), hiddenMemberIds.end(), m.id) != hiddenMemberIds.end()) continue;
        visible.push_back(&m);
    }
    std::sort(visible.begin(), visible.end(),
              [](const TubeCore::TubeFrameMember* a, const TubeCore::TubeFrameMember* b) { return a->id < b->id; });

    const double pad = std::max(0.0, std::isfinite(junctionSearchPadMm) ? junctionSearchPadMm : 5.0);
    std::vector<JunctionCluster> clusters;

    for (std::size_t i = 0; i < visible.size(); ++i) {
        for (std::size_t j = i + 1; j < visible.size(); ++j) {
            const auto* a = visible[i];
            const auto* b = visible[j];
            const double maxDist = a->boundingRadiusMm() + b->boundingRadiusMm() + pad;
            const auto hits = TubeCore::TubeNotchEngine::findJunctions(*a, *b, maxDist);
            for (const auto& h : hits) {
                const double mergeTol = std::max(5.0, 0.5 * std::min(a->boundingRadiusMm(), b->boundingRadiusMm()));
                JunctionCluster* merged = nullptr;
                for (auto& c : clusters) {
                    if ((c.positionMm - h.junctionPoint).norm() <= mergeTol) {
                        merged = &c;
                        break;
                    }
                }
                if (merged) {
                    const double n = static_cast<double>(merged->hitCount);
                    merged->positionMm = (merged->positionMm * n + h.junctionPoint) / (n + 1.0);
                    ++merged->hitCount;
                    appendUniqueId(merged->memberIds, a->id);
                    appendUniqueId(merged->memberIds, b->id);
                    merged->centerlineDistanceMm = std::min(merged->centerlineDistanceMm, h.distanceMm);
                } else {
                    JunctionCluster jc;
                    jc.positionMm = h.junctionPoint;
                    jc.memberIds = {a->id, b->id};
                    jc.intersectionAngleDeg = h.intersectionAngleDeg;
                    jc.centerlineDistanceMm = h.distanceMm;
                    clusters.push_back(std::move(jc));
                }
            }
        }
    }

    std::sort(clusters.begin(), clusters.end(), [](const JunctionCluster& a, const JunctionCluster& b) {
        if (std::abs(a.positionMm.x() - b.positionMm.x()) > 1e-2) return a.positionMm.x() < b.positionMm.x();
        if (std::abs(a.positionMm.y() - b.positionMm.y()) > 1e-2) return a.positionMm.y() < b.positionMm.y();
        return a.positionMm.z() < b.positionMm.z();
    });

    std::map<int, QJsonArray> memberJunctionIds;
    QJsonArray junctionsArr;
    for (std::size_t idx = 0; idx < clusters.size(); ++idx) {
        auto& c = clusters[idx];
        c.nodeId = QStringLiteral("J%1").arg(static_cast<int>(idx + 1));
        std::sort(c.memberIds.begin(), c.memberIds.end());
        QJsonArray mIdsArr;
        QJsonArray mHandlesArr;
        for (int mid : c.memberIds) {
            mIdsArr.append(mid);
            mHandlesArr.append(QStringLiteral("T%1").arg(mid));
            memberJunctionIds[mid].append(c.nodeId);
        }
        junctionsArr.append(QJsonObject{
            {QStringLiteral("nodeId"), c.nodeId},
            {QStringLiteral("positionMm"), vec3Json(c.positionMm)},
            {QStringLiteral("memberIds"), mIdsArr},
            {QStringLiteral("memberHandles"), mHandlesArr},
            {QStringLiteral("intersectionAngleDeg"), std::round(c.intersectionAngleDeg * 100.0) / 100.0},
            {QStringLiteral("centerlineDistanceMm"), std::round(c.centerlineDistanceMm * 1000.0) / 1000.0}
        });
    }

    QJsonArray membersArr;
    for (const auto* tm : visible) {
        QJsonObject mo{
            {QStringLiteral("id"), tm->id},
            {QStringLiteral("handle"), QStringLiteral("T%1").arg(tm->id)},
            {QStringLiteral("name"), tm->name()},
            {QStringLiteral("role"), roleKeyString(tm->role())},
            {QStringLiteral("kind"), tm->kind == TubeCore::TubeMemberKind::BentTube
                ? QStringLiteral("BentTube") : QStringLiteral("CutWeldMember")},
            {QStringLiteral("odMm"), std::round(tm->outerDiameterMm() * 1000.0) / 1000.0},
            {QStringLiteral("wallMm"), std::round(tm->wallThicknessMm() * 1000.0) / 1000.0},
            {QStringLiteral("hasNotch"), tm->hasNotch},
            {QStringLiteral("junctionNodes"), memberJunctionIds[tm->id]}
        };
        if (tm->kind == TubeCore::TubeMemberKind::BentTube) {
            QJsonArray piArr;
            for (const auto& p : tm->bentSpec.piPoints) piArr.append(vec3Json(p));
            mo[QStringLiteral("piPoints")] = piArr;
            mo[QStringLiteral("clrMm")] = std::round(tm->bentSpec.clrMm * 1000.0) / 1000.0;
            mo[QStringLiteral("developedLengthMm")] = std::round(tm->bentValidation.totalDevelopedLengthMm * 100.0) / 100.0;
            QJsonArray segArr;
            const auto& straights = tm->bentValidation.straightSegments;
            const auto& arcs = tm->bentValidation.bendArcs;
            const std::size_t nMax = std::max(straights.size(), arcs.size());
            for (std::size_t k = 0; k < nMax; ++k) {
                if (k < straights.size()) {
                    const auto& s = straights[k];
                    segArr.append(QJsonObject{
                        {QStringLiteral("isArc"), false},
                        {QStringLiteral("start"), vec3Json(s.pStart)},
                        {QStringLiteral("end"), vec3Json(s.pEnd)},
                        {QStringLiteral("lengthMm"), std::round(s.lengthMm * 100.0) / 100.0}
                    });
                }
                if (k < arcs.size()) {
                    const auto& a = arcs[k];
                    segArr.append(QJsonObject{
                        {QStringLiteral("isArc"), true},
                        {QStringLiteral("start"), vec3Json(a.pTangentIn)},
                        {QStringLiteral("mid"), vec3Json(a.pArcMid)},
                        {QStringLiteral("end"), vec3Json(a.pTangentOut)},
                        {QStringLiteral("radiusMm"), std::round(a.radiusMm * 100.0) / 100.0},
                        {QStringLiteral("angleDeg"), std::round(a.angleDeg * 100.0) / 100.0}
                    });
                }
            }
            mo[QStringLiteral("segments")] = segArr;
        } else {
            // DEC-SC-004: CutWeldMember strictly emits start/end without CLR/bend fields.
            const double len = (tm->cutWeldSpec.endPoint - tm->cutWeldSpec.startPoint).norm();
            mo[QStringLiteral("start")] = vec3Json(tm->cutWeldSpec.startPoint);
            mo[QStringLiteral("end")] = vec3Json(tm->cutWeldSpec.endPoint);
            mo[QStringLiteral("developedLengthMm")] = std::round(len * 100.0) / 100.0;
            if (tm->isBoxSection()) {
                mo[QStringLiteral("sectionProfile")] = profileKeyString(tm->cutWeldSpec.sectionProfile);
                mo[QStringLiteral("sectionWidthMm")] = std::round(tm->cutWeldSpec.sectionWidthMm * 1000.0) / 1000.0;
                mo[QStringLiteral("sectionHeightMm")] = std::round(tm->cutWeldSpec.sectionHeightMm * 1000.0) / 1000.0;
                mo[QStringLiteral("cornerRadiusMm")] = std::round(tm->cutWeldSpec.cornerRadiusMm * 1000.0) / 1000.0;
                mo[QStringLiteral("alignment")] = alignmentKeyString(tm->cutWeldSpec.alignment);
                mo[QStringLiteral("rotationDeg")] = std::round(tm->cutWeldSpec.rotationDeg * 1000.0) / 1000.0;
            }
        }
        membersArr.append(mo);
    }

    QJsonObject out{
        {QStringLiteral("schemaVersion"), QStringLiteral("tube_centerline_graph.v1")},
        {QStringLiteral("units"), QStringLiteral("mm")},
        {QStringLiteral("memberCount"), static_cast<int>(visible.size())},
        {QStringLiteral("junctionCount"), static_cast<int>(clusters.size())},
        {QStringLiteral("members"), membersArr},
        {QStringLiteral("junctionNodes"), junctionsArr}
    };
    if (!assembly.notchJoints().empty()) {
        QJsonArray njArr;
        for (const auto& nj : assembly.notchJoints()) {
            njArr.append(QJsonObject{
                {QStringLiteral("jointId"), nj.jointId},
                {QStringLiteral("branchHandle"), QStringLiteral("T%1").arg(nj.branchMemberId)},
                {QStringLiteral("headerHandle"), QStringLiteral("T%1").arg(nj.headerMemberId)},
                {QStringLiteral("mode"), notchModeKeyString(nj.mode)},
                {QStringLiteral("weldGapMm"), nj.weldGapMm},
                {QStringLiteral("valid"), nj.valid}
            });
        }
        out[QStringLiteral("notchJoints")] = njArr;
    }
    if (!assembly.slotCuts().empty()) {
        QJsonArray scArr;
        for (const auto& sc : assembly.slotCuts()) {
            scArr.append(QJsonObject{
                {QStringLiteral("slotCutId"), sc.slotCutId},
                {QStringLiteral("targetHandle"), QStringLiteral("T%1").arg(sc.targetMemberId)},
                {QStringLiteral("label"), sc.label},
                {QStringLiteral("valid"), sc.valid}
            });
        }
        out[QStringLiteral("slotCuts")] = scArr;
    }
    return out;
}

} // namespace TubeCAD::Workspace
