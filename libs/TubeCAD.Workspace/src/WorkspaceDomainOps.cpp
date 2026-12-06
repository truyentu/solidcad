// libs/TubeCAD.Workspace/src/WorkspaceDomainOps.cpp
// Layer 2 reversible TubeCore domain executor for CadTransaction::WorkspaceDomainOp (ZERO VTK/QtGui).
#include "WorkspaceDomainOps.h"
#include "WorkspaceSheetMetalDomainOps.h"
#include "WorkspaceSurfaceDomainOps.h"
#include "WorkspaceTubeV2DomainOps.h"

#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/SheetMetalCore/SheetMetalCodec.h>
#include <TubeCAD/TubeCore/AutoNotchSolver.h>
#include <TubeCAD/TubeCore/CornerGussetAndTabSlot.h>
#include <TubeCAD/TubeCore/TubeDieCatalog.h>
#include <TubeCAD/TubeCore/TubeEndCapBuilder.h>
#include <TubeCAD/TubeCore/TubeFrameCodec.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <gp_Mat.hxx>

#include <QCryptographicHash>
#include <QJsonArray>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Workspace {

namespace {

TubeCore::TubeRole parseTubeRole(const QString& s)
{
    if (s.compare(QLatin1String("MainHoop"), Qt::CaseInsensitive) == 0) return TubeCore::TubeRole::MainHoop;
    if (s.compare(QLatin1String("APillarHalo"), Qt::CaseInsensitive) == 0) return TubeCore::TubeRole::APillarHalo;
    if (s.compare(QLatin1String("DoorBar"), Qt::CaseInsensitive) == 0) return TubeCore::TubeRole::DoorBar;
    if (s.compare(QLatin1String("CrossBar"), Qt::CaseInsensitive) == 0) return TubeCore::TubeRole::CrossBar;
    if (s.compare(QLatin1String("GussetBrace"), Qt::CaseInsensitive) == 0) return TubeCore::TubeRole::GussetBrace;
    return TubeCore::TubeRole::Custom;
}

int parseTubeMemberRef(const Model::ParamBag& bag, const QString& key, int fallback = -1)
{
    const auto* pv = bag.find(key);
    if (!pv) return fallback;
    if (pv->kind == Model::ParamKind::ObjectIdRef || pv->kind == Model::ParamKind::Integer) {
        if (pv->intVal > 0) return pv->intVal;
    }
    QString s = pv->stringVal.trimmed();
    if (s.startsWith(QLatin1Char('T'), Qt::CaseInsensitive)) s = s.mid(1);
    bool ok = false;
    const int parsed = s.toInt(&ok);
    return ok ? parsed : fallback;
}

int addSolidShapeToPartDoc(Model::PartDocument& doc, const TopoDS_Shape& shape, const QString& name)
{
    auto imp = std::make_unique<Model::ImportedBodyFeature>(doc.nextObjectId());
    imp->setName(name);
    imp->setImportedShape(shape);
    const int fid = imp->id();
    doc.addFeature(std::move(imp));
    doc.recompute();
    return fid;
}

} // namespace

QJsonObject WorkspaceDomainExecutor::captureDomainState() const
{
    if (!m_ws) return {};
    QJsonObject o = detail::captureScanDomainState(*m_ws);
    if (!m_ws->tubeAssembly().members().empty()) {
        o[QStringLiteral("tubeFrame")] = TubeCore::TubeFrameCodec::serializeAssembly(
            m_ws->tubeAssembly(), m_ws->hiddenTubeMemberIds());
    }
    if (!m_ws->sheetMetalAssembly().empty()) {
        o[QStringLiteral("sheetMetal")] = SheetMetalCore::SheetMetalCodec::serializeAssembly(
            m_ws->sheetMetalAssembly());
    }
    if (const QJsonObject surf = detail::captureSurfaceDomainState(*m_ws); !surf.isEmpty()) {
        o[QStringLiteral("surface")] = surf;
    }
    return o;
}

bool WorkspaceDomainExecutor::restoreDomainState(const QJsonObject& snap, QString* errorOut)
{
    if (!m_ws) return false;
    m_ws->tubeAssembly().clear();
    m_ws->hiddenTubeMemberIds().clear();
    m_ws->sheetMetalAssembly().clear();
    if (snap.contains(QStringLiteral("tubeFrame")) && snap.value(QStringLiteral("tubeFrame")).isObject()) {
        if (!TubeCore::TubeFrameCodec::deserializeAssembly(
                snap.value(QStringLiteral("tubeFrame")).toObject(),
                m_ws->tubeAssembly(),
                &m_ws->hiddenTubeMemberIds(),
                errorOut)) {
            return false;
        }
    }
    if (snap.contains(QStringLiteral("sheetMetal")) && snap.value(QStringLiteral("sheetMetal")).isObject()) {
        if (!SheetMetalCore::SheetMetalCodec::deserializeAssembly(
                snap.value(QStringLiteral("sheetMetal")).toObject(),
                m_ws->sheetMetalAssembly(),
                true,
                errorOut)) {
            return false;
        }
    }
    if (!detail::restoreSurfaceDomainState(*m_ws, snap, errorOut)) {
        return false;
    }
    return detail::restoreScanDomainState(*m_ws, snap, errorOut);
}

void WorkspaceDomainExecutor::appendDomainGeometricDigest(QCryptographicHash& sha, const CadWorkspaceDocument& ws)
{
    auto addCanon = [&](double val, int prec = 3) {
        const double c = (!std::isfinite(val) || std::abs(val) < 1e-6) ? 0.0 : val;
        sha.addData(QByteArray::number(c, 'f', prec));
    };
    auto addVec3 = [&](const Eigen::Vector3d& v) {
        addCanon(v.x(), 3); sha.addData(",");
        addCanon(v.y(), 3); sha.addData(",");
        addCanon(v.z(), 3);
    };

    sha.addData("|tube:");
    sha.addData(QByteArray::number(static_cast<int>(ws.tubeAssembly().members().size())));
    for (const auto& tm : ws.tubeAssembly().members()) {
        sha.addData("|");
        sha.addData(QByteArray::number(tm.id));
        sha.addData(tm.kind == TubeCore::TubeMemberKind::BentTube ? ":B:" : ":C:");
        sha.addData(QByteArray::number(static_cast<int>(tm.role())));
        sha.addData(tm.hasNotch ? ":N:" : ":U:");
        addCanon(tm.outerDiameterMm(), 3); sha.addData(":");
        addCanon(tm.wallThicknessMm(), 3); sha.addData(":");
        if (tm.kind == TubeCore::TubeMemberKind::BentTube) {
            addCanon(tm.bentSpec.clrMm, 3); sha.addData(":");
            addCanon(tm.bentSpec.minClampLengthMm, 3); sha.addData(":");
            addCanon(tm.bentSpec.maxBendAngleDeg, 3);
            for (const auto& pt : tm.bentSpec.piPoints) {
                sha.addData(";");
                addVec3(pt);
            }
        } else {
            addVec3(tm.cutWeldSpec.startPoint); sha.addData("->");
            addVec3(tm.cutWeldSpec.endPoint);
            // F10: Preserve 100% identical hash for default RoundChs members; hash extra box fields only when non-default.
            if (tm.cutWeldSpec.sectionProfile != TubeCore::TubeSectionProfile::RoundChs ||
                tm.cutWeldSpec.alignment != TubeCore::ProfileAlignment::Center ||
                std::abs(tm.cutWeldSpec.rotationDeg) > 1e-6) {
                sha.addData("|P:"); sha.addData(QByteArray::number(static_cast<int>(tm.cutWeldSpec.sectionProfile)));
                sha.addData(":"); addCanon(tm.cutWeldSpec.sectionWidthMm, 2);
                sha.addData("x"); addCanon(tm.cutWeldSpec.sectionHeightMm, 2);
                sha.addData(":A"); sha.addData(QByteArray::number(static_cast<int>(tm.cutWeldSpec.alignment)));
                sha.addData(":R"); addCanon(tm.cutWeldSpec.rotationDeg, 2);
            }
        }
        if (!tm.activeShape().IsNull()) {
            try {
                GProp_GProps vp, sp;
                BRepGProp::VolumeProperties(tm.activeShape(), vp);
                BRepGProp::SurfaceProperties(tm.activeShape(), sp);
                const gp_Pnt com = vp.CentreOfMass();
                const gp_Mat inr = vp.MatrixOfInertia();
                const double invM = 1.0 / std::max(1.0, std::abs(vp.Mass()));
                sha.addData("|V:"); addCanon(std::abs(vp.Mass()), 2);
                sha.addData("|A:"); addCanon(std::abs(sp.Mass()), 2);
                sha.addData("|M:"); addCanon(com.X(), 3); sha.addData(",");
                addCanon(com.Y(), 3); sha.addData(","); addCanon(com.Z(), 3);
                sha.addData("|I:");
                addCanon(inr(1, 1) * invM, 2); sha.addData(",");
                addCanon(inr(2, 2) * invM, 2); sha.addData(",");
                addCanon(inr(3, 3) * invM, 2); sha.addData(",");
                addCanon(inr(1, 2) * invM, 2); sha.addData(",");
                addCanon(inr(1, 3) * invM, 2); sha.addData(",");
                addCanon(inr(2, 3) * invM, 2);
            } catch (const Standard_Failure&) {
            }
        }
    }
    if (!ws.hiddenTubeMemberIds().empty()) {
        std::vector<int> hIds = ws.hiddenTubeMemberIds();
        std::sort(hIds.begin(), hIds.end());
        sha.addData("|hid:");
        for (int hid : hIds) {
            sha.addData(QByteArray::number(hid));
            sha.addData(",");
        }
    }
    detail::appendScanDomainDigest(sha, ws);
    detail::appendSheetMetalDomainDigest(sha, ws);
    detail::appendSurfaceDomainDigest(sha, ws);
}

QString WorkspaceDomainExecutor::computeExtraDomainHash() const
{
    if (!m_ws) return {};
    if (m_ws->tubeAssembly().members().empty() && m_ws->scanState().empty() &&
        m_ws->hiddenTubeMemberIds().empty() && m_ws->sheetMetalAssembly().empty() &&
        !detail::hasSurfaceDomainFeatures(*m_ws)) {
        return {}; // Preserves 100% bit-exact PartDocument hash when no tube/scan/sheet/surface domain state is used
    }
    QCryptographicHash sha(QCryptographicHash::Sha256);
    appendDomainGeometricDigest(sha, *m_ws);
    return QStringLiteral("_") + QString::fromLatin1(sha.result().toHex().left(16));
}

bool WorkspaceDomainExecutor::executeDomainOp(const QString& domainTypeId,
                                              const QString& name,
                                              Model::ParamBag& bag,
                                              std::vector<int>& outCreatedPartFeatureIds,
                                              QString* errorOut)
{
    outCreatedPartFeatureIds.clear();
    if (!m_ws) return false;
    if (domainTypeId.startsWith(QLatin1String("scan."))) {
        return detail::executeScanDomainOp(*m_ws, domainTypeId, name, bag, errorOut);
    }
    if (domainTypeId.startsWith(QLatin1String("sheet."))) {
        return detail::executeSheetMetalDomainOp(*m_ws, domainTypeId, name, bag, errorOut);
    }
    if (domainTypeId.startsWith(QLatin1String("surface."))) {
        return detail::executeSurfaceDomainOp(*m_ws, domainTypeId, name, bag, outCreatedPartFeatureIds, errorOut);
    }

    auto& tubes = m_ws->tubeAssembly();

    if (domainTypeId == QLatin1String("tube.bent_member")) {
        TubeCore::BentTubeSpec spec;
        spec.id = bag.intOr(QStringLiteral("memberId"), 0);
        spec.name = name.isEmpty() ? bag.stringOr(QStringLiteral("name"), QStringLiteral("BentTube")) : name;
        spec.role = parseTubeRole(bag.stringOr(QStringLiteral("role"), QStringLiteral("MainHoop")));
        spec.piPoints = bag.vec3ListOr(QStringLiteral("piPoints"));
        spec.dieId = bag.stringOr(QStringLiteral("dieId"));
        spec.outerDiameterMm = bag.lengthOr(QStringLiteral("outerDiameterMm"), 48.3);
        spec.wallThicknessMm = bag.lengthOr(QStringLiteral("wallThicknessMm"), 3.0);
        spec.clrMm = bag.lengthOr(QStringLiteral("clrMm"), 145.0);
        spec.minClampLengthMm = bag.lengthOr(QStringLiteral("minClampLengthMm"), 75.0);
        spec.maxBendAngleDeg = bag.angleOr(QStringLiteral("maxBendAngleDeg"), 180.0);
        if (!spec.dieId.isEmpty()) {
            if (const auto die = TubeCore::TubeDieCatalog{}.findById(spec.dieId); die.has_value()) {
                spec.outerDiameterMm = die->outerDiameterMm;
                spec.clrMm = die->clrMm;
                spec.minClampLengthMm = die->minClampLengthMm;
                spec.maxBendAngleDeg = die->maxBendAngleDeg;
            }
        }
        const int id = tubes.addBentTube(spec, errorOut);
        if (id <= 0) return false;
        bag.setInt(QStringLiteral("assignedMemberId"), id);
        return true;
    }

    if (domainTypeId == QLatin1String("tube.cut_weld_member")) {
        TubeCore::CutWeldMemberSpec spec;
        spec.id = bag.intOr(QStringLiteral("memberId"), 0);
        spec.name = name.isEmpty() ? bag.stringOr(QStringLiteral("name"), QStringLiteral("CutWeldTube")) : name;
        spec.role = parseTubeRole(bag.stringOr(QStringLiteral("role"), QStringLiteral("CrossBar")));
        spec.startPoint = bag.vec3Or(QStringLiteral("startPoint"), Eigen::Vector3d::Zero());
        spec.endPoint = bag.vec3Or(QStringLiteral("endPoint"), Eigen::Vector3d(500.0, 0.0, 0.0));
        spec.outerDiameterMm = bag.lengthOr(QStringLiteral("outerDiameterMm"), 38.0);
        spec.wallThicknessMm = bag.lengthOr(QStringLiteral("wallThicknessMm"), 2.5);
        if (bag.contains(QStringLiteral("sectionProfile"))) {
            spec.sectionProfile = detail::parseTubeSectionProfile(bag.stringOr(QStringLiteral("sectionProfile")));
        }
        if (spec.sectionProfile != TubeCore::TubeSectionProfile::RoundChs) {
            spec.sectionWidthMm = bag.lengthOr(QStringLiteral("sectionWidthMm"), spec.outerDiameterMm);
            spec.sectionHeightMm = (spec.sectionProfile == TubeCore::TubeSectionProfile::SquareShs)
                ? spec.sectionWidthMm
                : bag.lengthOr(QStringLiteral("sectionHeightMm"), spec.sectionWidthMm);
            spec.outerDiameterMm = std::min(spec.sectionWidthMm, spec.sectionHeightMm);
        }
        if (bag.contains(QStringLiteral("cornerRadiusMm"))) {
            spec.cornerRadiusMm = bag.lengthOr(QStringLiteral("cornerRadiusMm"), 0.0);
        }
        if (bag.contains(QStringLiteral("alignment"))) {
            spec.alignment = detail::parseProfileAlignment(bag.stringOr(QStringLiteral("alignment")));
        }
        if (bag.contains(QStringLiteral("rotationDeg"))) {
            spec.rotationDeg = bag.angleOr(QStringLiteral("rotationDeg"), 0.0);
        }
        if (bag.contains(QStringLiteral("refUpHint"))) {
            spec.refUpHint = bag.vec3Or(QStringLiteral("refUpHint"), Eigen::Vector3d::UnitZ());
        }
        const int id = tubes.addCutWeldMember(spec, errorOut);
        if (id <= 0) return false;
        bag.setInt(QStringLiteral("assignedMemberId"), id);
        return true;
    }

    if (domainTypeId == QLatin1String("tube.notch")) {
        const int branchId = parseTubeMemberRef(bag, QStringLiteral("branchId"));
        const int headerId = parseTubeMemberRef(bag, QStringLiteral("headerId"));
        const auto* br = tubes.member(branchId);
        const auto* hd = tubes.member(headerId);
        if (!br || !hd) {
            if (errorOut) *errorOut = QStringLiteral("tube.notch requires valid branchId (%1) and headerId (%2)").arg(branchId).arg(headerId);
            return false;
        }
        TubeCore::NotchRequest req;
        req.branchId = branchId;
        req.headerId = headerId;
        const QString nt = bag.stringOr(QStringLiteral("notchType"), QStringLiteral("Cope"));
        req.type = (nt.compare(QLatin1String("Miter"), Qt::CaseInsensitive) == 0)
            ? TubeCore::NotchType::Miter : TubeCore::NotchType::Cope;
        const QString wm = bag.stringOr(QStringLiteral("wallMode"), QStringLiteral("InnerDiameter"));
        req.wallMode = (wm.compare(QLatin1String("OuterDiameter"), Qt::CaseInsensitive) == 0)
            ? TubeCore::LaserWallMode::OuterDiameter : TubeCore::LaserWallMode::InnerDiameter;
        req.weldGapMm = bag.lengthOr(QStringLiteral("weldGapMm"), 0.0);
        req.flipKeepSide = bag.boolOr(QStringLiteral("flipKeepSide"), false);
        if (bag.contains(QStringLiteral("pickPoint"))) {
            req.hasPickPoint = true;
            req.pickPoint = bag.vec3Or(QStringLiteral("pickPoint"), Eigen::Vector3d::Zero());
        }

        const auto res = TubeCore::TubeNotchEngine::applyNotchToShape(*br, br->activeShape(), *hd, req, &br->activeShapeHistory());
        if (!res.success || res.notchedShape.IsNull()) {
            if (errorOut) *errorOut = res.diagnosticMessage.isEmpty() ? res.errorCode : res.diagnosticMessage;
            return false;
        }
        tubes.setNotchedShape(branchId, res.notchedShape, &res.shapeHistory);
        if (req.type == TubeCore::NotchType::Miter) {
            TubeCore::NotchRequest revReq = req;
            revReq.branchId = headerId;
            revReq.headerId = branchId;
            const auto revRes = TubeCore::TubeNotchEngine::applyNotchToShape(*hd, hd->activeShape(), *br, revReq, &hd->activeShapeHistory());
            if (revRes.success && !revRes.notchedShape.IsNull()) {
                tubes.setNotchedShape(headerId, revRes.notchedShape, &revRes.shapeHistory);
            }
        }
        TubeCore::NotchJointSpec jSpec;
        jSpec.branchMemberId = branchId;
        jSpec.headerMemberId = headerId;
        jSpec.mode = (req.type == TubeCore::NotchType::Miter)
            ? TubeCore::NotchJointMode::Miter
            : (req.wallMode == TubeCore::LaserWallMode::OuterDiameter
                ? TubeCore::NotchJointMode::CopeLaserOd
                : TubeCore::NotchJointMode::CopeLaserId);
        jSpec.weldGapMm = req.weldGapMm;
        jSpec.flipSide = req.flipKeepSide;
        jSpec.valid = true;
        jSpec.diagnostic = res.diagnosticMessage;
        jSpec.junctionPointWorld = res.junctionPoint;
        tubes.addOrUpdateNotchJoint(jSpec);
        return true;
    }

    if (domainTypeId == QLatin1String("tube.auto_notch_all")) {
        TubeCore::AutoNotchOptions opts;
        const QString wm = bag.stringOr(QStringLiteral("wallMode"), QStringLiteral("InnerDiameter"));
        opts.wallMode = (wm.compare(QLatin1String("OuterDiameter"), Qt::CaseInsensitive) == 0)
            ? TubeCore::LaserWallMode::OuterDiameter : TubeCore::LaserWallMode::InnerDiameter;
        opts.weldGapMm = bag.lengthOr(QStringLiteral("weldGapMm"), 0.0);
        const auto rep = TubeCore::AutoNotchSolver::solve(tubes, opts);
        if (rep.failed > 0 && rep.succeeded == 0) {
            if (errorOut) *errorOut = QStringLiteral("AutoNotchSolver failed on all %1 junctions").arg(rep.failed);
            return false;
        }
        return true;
    }

    if (domainTypeId == QLatin1String("tube.mirror")) {
        const int srcId = parseTubeMemberRef(bag, QStringLiteral("sourceMemberId"));
        const auto* src = tubes.member(srcId);
        if (!src) {
            if (errorOut) *errorOut = QStringLiteral("tube.mirror sourceMemberId %1 not found").arg(srcId);
            return false;
        }
        Geometry::Plane pl = Geometry::Plane::YZ();
        if (bag.contains(QStringLiteral("mirrorPlane"))) {
            pl = bag.planeOr(QStringLiteral("mirrorPlane"), pl);
        } else {
            const QString ps = bag.stringOr(QStringLiteral("planeName"), QStringLiteral("YZ"));
            if (ps.compare(QLatin1String("XZ"), Qt::CaseInsensitive) == 0) pl = Geometry::Plane::XZ();
            else if (ps.compare(QLatin1String("XY"), Qt::CaseInsensitive) == 0) pl = Geometry::Plane::XY();
        }
        const auto mres = TubeCore::MirrorTubeOp::mirrorMember(*src, pl, 0, name);
        if (!mres.success) {
            if (errorOut) *errorOut = mres.message.isEmpty() ? mres.errorCode : mres.message;
            return false;
        }
        const int newId = (mres.mirroredMember.kind == TubeCore::TubeMemberKind::BentTube)
            ? tubes.addBentTube(mres.mirroredMember.bentSpec, errorOut)
            : tubes.addCutWeldMember(mres.mirroredMember.cutWeldSpec, errorOut);
        if (newId <= 0) return false;
        bag.setInt(QStringLiteral("assignedMemberId"), newId);
        return true;
    }

    bool handledV2 = false;
    const bool okV2 = detail::executeTubeV2DomainOp(
        *m_ws, domainTypeId, name, bag, outCreatedPartFeatureIds, errorOut, handledV2);
    if (handledV2) return okV2;

    if (errorOut) *errorOut = QStringLiteral("Unsupported WorkspaceDomainOp '%1'").arg(domainTypeId);
    return false;
}

} // namespace TubeCAD::Workspace
