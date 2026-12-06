// libs/TubeCAD.Workspace/src/VerifierLoopDfmOracles.cpp
// Layer 2 5-Oracle Shop-Floor DFM Evaluator for VerifierLoop (AD-03, ZERO VTK/QtGui/QtWidgets).
#include "VerifierLoopInternal.h"
#include "VerifierLoopDfmHardening.h"
#include "VerifierLoopTubeV2Oracles.h"

#include <TubeCAD/Model/Features/ExtrudeUpToStl.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>
#include <TubeCAD/TubeCore/TubeDfmClearance.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_MakeShell.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_State.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Shell.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>

namespace TubeCAD::Workspace::detail {

namespace {

double distPointToSegment3D(const Eigen::Vector3d& p,
                            const Eigen::Vector3d& a,
                            const Eigen::Vector3d& b) noexcept
{
    const Eigen::Vector3d ab = b - a;
    const double lenSq = ab.squaredNorm();
    if (lenSq <= 1e-18) return (p - a).norm();
    const double t = std::clamp((p - a).dot(ab) / lenSq, 0.0, 1.0);
    return (p - (a + t * ab)).norm();
}

double distPointToTubeCenterline(const Eigen::Vector3d& p,
                                 const TubeCore::TubeFrameMember& hdr,
                                 double extMm) noexcept
{
    if (hdr.kind == TubeCore::TubeMemberKind::CutWeldMember) {
        const Eigen::Vector3d d = hdr.cutWeldSpec.endPoint - hdr.cutWeldSpec.startPoint;
        const Eigen::Vector3d u = (d.norm() > 1e-9) ? Eigen::Vector3d(d.normalized()) : Eigen::Vector3d::UnitX();
        return distPointToSegment3D(p, hdr.cutWeldSpec.startPoint - extMm * u, hdr.cutWeldSpec.endPoint + extMm * u);
    }
    double best = std::numeric_limits<double>::infinity();
    const auto& segs = hdr.bentValidation.straightSegments;
    for (std::size_t k = 0; k < segs.size(); ++k) {
        const Eigen::Vector3d a = (k == 0) ? Eigen::Vector3d(segs[k].pStart - extMm * segs[k].dir) : segs[k].pStart;
        const Eigen::Vector3d b = (k + 1 == segs.size()) ? Eigen::Vector3d(segs[k].pEnd + extMm * segs[k].dir) : segs[k].pEnd;
        best = std::min(best, distPointToSegment3D(p, a, b));
    }
    for (const auto& arc : hdr.bentValidation.bendArcs) {
        const Eigen::Vector3d n = (arc.arcNormal.norm() > 1e-9) ? Eigen::Vector3d(arc.arcNormal.normalized()) : Eigen::Vector3d::UnitZ();
        const Eigen::Vector3d v = p - arc.arcCenter;
        const Eigen::Vector3d vPl = v - v.dot(n) * n;
        const double rPl = vPl.norm();
        const Eigen::Vector3d uIn = (arc.pTangentIn - arc.arcCenter).normalized();
        const Eigen::Vector3d uMid = (arc.pArcMid - arc.arcCenter).normalized();
        if (rPl > 1e-9 && (vPl / rPl).dot(uMid) >= uIn.dot(uMid) - 1e-7) {
            best = std::min(best, (p - (arc.arcCenter + arc.radiusMm * (vPl / rPl))).norm());
        } else {
            best = std::min({best, (p - arc.pTangentIn).norm(), (p - arc.pTangentOut).norm()});
        }
    }
    return best;
}

} // namespace

double evaluateAllShopFloorDfmOracles(
    const CadWorkspaceDocument& ws,
    const VerifyOptions& opts,
    const std::vector<Model::SolidBodyRecord>& activeBodies,
    const std::vector<const TubeCore::TubeFrameMember*>& visibleTubes,
    const std::vector<TopoDS_Shape>& allCandidateShapes,
    SandboxVerifyReport& rep)
{
    double dfmPenalty = 0.0;
    const Model::PartDocument& part = ws.partDocument();

    std::optional<TubeCore::StlClearanceContext> stlClearCtx;
    std::optional<Model::StlExtrudeTarget> stlWrenchTarget;
    if (ws.rawScanMesh() && !ws.rawScanMesh()->empty() && ws.scanBvh() && !ws.scanBvh()->empty()) {
        TubeCore::StlClearanceContext sc;
        sc.rawMesh = ws.rawScanMesh();
        sc.bvh = ws.scanBvh();
        sc.transform = ws.scanState().transform;
        if (ws.scanState().cropActive && ws.scanState().cropBox.valid) sc.cropBox = ws.scanState().cropBox;
        if (!ws.scanState().hiddenTriangleFlags.empty()) {
            sc.hiddenFlags = std::make_shared<const std::vector<uint8_t>>(ws.scanState().hiddenTriangleFlags);
        }
        if (sc.isValid()) stlClearCtx = sc;

        Model::StlExtrudeTarget wt;
        wt.rawMesh = sc.rawMesh;
        wt.bvh = sc.bvh;
        wt.transform = sc.transform;
        wt.cropBox = sc.cropBox;
        wt.hiddenFlags = sc.hiddenFlags;
        if (wt.isValid()) stlWrenchTarget = wt;
    }

    // DFM Oracle 1: BentTubeValidator (Min Clamp & Bend Overlap)
    for (const auto* tm : visibleTubes) {
        if (tm->kind != TubeCore::TubeMemberKind::BentTube) continue;
        const auto vrep = TubeCore::BentTubeValidator::validate(tm->bentSpec);
        if (!vrep.valid || vrep.hasClampViolation) {
            ++rep.bentTubeViolationCount;
            dfmPenalty += 0.55;
            appendVerifyDiag(rep, QStringLiteral("WARN"),
                vrep.errorCode.isEmpty() ? QStringLiteral("ERR_MIN_CLAMP_VIOLATION") : vrep.errorCode,
                QStringLiteral("T%1").arg(tm->id), vrep.message);
        }
    }

    // DFM Oracle 2 & 4b: TubeNotchEngine (Laser ID pen == 0.000 mm) & TigTorchClearanceChecker (24-pt)
    for (std::size_t i = 0; i < visibleTubes.size(); ++i) {
        for (std::size_t j = i + 1; j < visibleTubes.size(); ++j) {
            const auto* mA = visibleTubes[i];
            const auto* mB = visibleTubes[j];
            const double searchDist = mA->boundingRadiusMm() + mB->boundingRadiusMm() + 1.0;
            const auto junctions = TubeCore::TubeNotchEngine::findJunctions(*mA, *mB, searchDist);
            for (const auto& junc : junctions) {
                const double touchDist = mA->boundingRadiusMm() + mB->boundingRadiusMm() - 0.5;
                if (junc.distanceMm > touchDist) continue;

                auto distToTubeEnds = [](const TubeCore::TubeFrameMember& tm, const Eigen::Vector3d& pt) -> double {
                    if (tm.kind == TubeCore::TubeMemberKind::CutWeldMember) {
                        return std::min((pt - tm.cutWeldSpec.startPoint).norm(), (pt - tm.cutWeldSpec.endPoint).norm());
                    }
                    if (!tm.bentSpec.piPoints.empty()) {
                        return std::min((pt - tm.bentSpec.piPoints.front()).norm(), (pt - tm.bentSpec.piPoints.back()).norm());
                    }
                    return 1e9;
                };
                const double endThresh = 1.6 * std::max(mA->boundingRadiusMm(), mB->boundingRadiusMm());
                const double endDistA = distToTubeEnds(*mA, junc.pointOnA);
                const double endDistB = distToTubeEnds(*mB, junc.pointOnB);

                const TubeCore::TubeFrameMember* branch = nullptr;
                const TubeCore::TubeFrameMember* header = nullptr;
                bool headerContinuousAtJunc = false;
                if (endDistA <= endThresh && endDistB > endThresh) {
                    branch = mA; header = mB; headerContinuousAtJunc = true;
                } else if (endDistB <= endThresh && endDistA > endThresh) {
                    branch = mB; header = mA; headerContinuousAtJunc = true;
                } else if (mA->hasNotch && !mB->hasNotch) {
                    branch = mA; header = mB;
                } else if (mB->hasNotch && !mA->hasNotch) {
                    branch = mB; header = mA;
                } else if (TubeCore::tubeRolePriorityRank(mA->role()) >= TubeCore::tubeRolePriorityRank(mB->role())) {
                    branch = mA; header = mB;
                } else {
                    branch = mB; header = mA;
                }

                const double rHdr = header->outerRadiusMm();
                const double extHdr = std::max(15.0, 2.0 * rHdr);
                const double localWin = branch->outerRadiusMm() + rHdr + branch->wallThicknessMm() + 8.0;
                bool isUnnotchedClash = false;

                const bool isBoxPair = isBoxSectionJunction(*branch, *header);
                if (isBoxPair) {
                    isUnnotchedClash = hasRealBoxTubeClash(*branch, *header);
                } else if (mA->hasNotch && mB->hasNotch && !headerContinuousAtJunc) {
                    try {
                        BRepAlgoAPI_Common clashOp(branch->activeShape(), header->activeShape());
                        clashOp.SetRunParallel(Standard_False);
                        clashOp.Build();
                        if (clashOp.IsDone() && !clashOp.Shape().IsNull() &&
                            TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(clashOp.Shape()) > 1.0) {
                            isUnnotchedClash = true;
                        }
                    } catch (const Standard_Failure&) {
                    }
                } else if (!branch->activeShape().IsNull()) {
                    try {
                        for (TopExp_Explorer eExp(branch->activeShape(), TopAbs_EDGE); eExp.More() && !isUnnotchedClash; eExp.Next()) {
                            const TopoDS_Edge edge = TopoDS::Edge(eExp.Current());
                            if (edge.IsNull() || BRep_Tool::Degenerated(edge)) continue;
                            BRepAdaptor_Curve crv(edge);
                            const double u0 = crv.FirstParameter(), u1 = crv.LastParameter();
                            if (!std::isfinite(u0) || !std::isfinite(u1) || std::abs(u1 - u0) <= 1e-7) continue;
                            for (int sIdx = 0; sIdx <= 12; ++sIdx) {
                                const gp_Pnt gp = crv.Value(u0 + (u1 - u0) * (static_cast<double>(sIdx) / 12));
                                const Eigen::Vector3d p(gp.X(), gp.Y(), gp.Z());
                                if ((p - junc.junctionPoint).norm() > localWin) continue;
                                if (distPointToTubeCenterline(p, *header, extHdr) < rHdr - 0.25) {
                                    isUnnotchedClash = true;
                                    break;
                                }
                            }
                        }
                    } catch (const Standard_Failure&) {
                    }
                }

                if (isUnnotchedClash) {
                    ++rep.unnotchedIntersectionCount;
                    dfmPenalty += 0.55;
                    appendVerifyDiag(rep, QStringLiteral("WARN"), QStringLiteral("DFM_UNNOTCHED_TUBE_INTERSECTION"),
                        QStringLiteral("T%1_T%2").arg(branch->id).arg(header->id),
                        QStringLiteral("Intersecting tubes lack 4-axis Laser ID notch at junction."));
                    continue;
                }

                // Measure 4-axis radial laser inner-wall penetration directly on branch->activeShape() (round CHS only; E4)
                if (!isBoxPair && (!header->hasNotch || headerContinuousAtJunc) && !branch->activeShape().IsNull()) {
                    try {
                        GProp_GProps bProps;
                        BRepGProp::VolumeProperties(branch->activeShape(), bProps);
                        const gp_Pnt bComPnt = bProps.CentreOfMass();
                        const Eigen::Vector3d bCom(bComPnt.X(), bComPnt.Y(), bComPnt.Z());
                        const Eigen::Vector3d bAxisPt = (branch == mA) ? junc.pointOnA : junc.pointOnB;
                        Eigen::Vector3d bTan = (branch == mA) ? junc.tangentA : junc.tangentB;
                        if (bTan.norm() <= 1e-9) bTan = Eigen::Vector3d::UnitY();
                        bTan.normalize();
                        const Eigen::Vector3d aHat = ((junc.junctionPoint - bCom).dot(bTan) >= 0.0) ? bTan : -bTan;

                        const double rInner = branch->innerRadiusMm();
                        const double rOuter = branch->outerRadiusMm();
                        double maxJuncPen = 0.0;

                        for (TopExp_Explorer eExp(branch->activeShape(), TopAbs_EDGE); eExp.More(); eExp.Next()) {
                            const TopoDS_Edge edge = TopoDS::Edge(eExp.Current());
                            if (edge.IsNull() || BRep_Tool::Degenerated(edge)) continue;
                            BRepAdaptor_Curve crv(edge);
                            const double u0 = crv.FirstParameter(), u1 = crv.LastParameter();
                            if (!std::isfinite(u0) || !std::isfinite(u1) || std::abs(u1 - u0) <= 1e-7) continue;
                            gp_Pnt pm; gp_Vec dm;
                            crv.D1(0.5 * (u0 + u1), pm, dm);
                            if (dm.Magnitude() > 1e-9) {
                                const Eigen::Vector3d tDir = Eigen::Vector3d(dm.X(), dm.Y(), dm.Z()).normalized();
                                if (std::abs(tDir.dot(aHat)) > 0.995) continue;
                            }
                            constexpr int kSteps = 24;
                            for (int sIdx = 0; sIdx <= kSteps; ++sIdx) {
                                const gp_Pnt gp = crv.Value(u0 + (u1 - u0) * (static_cast<double>(sIdx) / kSteps));
                                const Eigen::Vector3d p(gp.X(), gp.Y(), gp.Z());
                                if ((p - junc.junctionPoint).norm() > localWin) continue;
                                const Eigen::Vector3d rel = p - bAxisPt;
                                const double sAx = rel.dot(aHat);
                                const Eigen::Vector3d rVec = rel - sAx * aHat;
                                const double r = rVec.norm();
                                if (r <= 1e-4) continue;

                                Eigen::Vector3d pTest = p;
                                if (std::abs(r - rOuter) < 0.12) {
                                    pTest = bAxisPt + sAx * aHat + rInner * (rVec / r);
                                } else if (std::abs(r - rInner) >= 0.12) {
                                    continue;
                                }
                                const double dHdr = distPointToTubeCenterline(pTest, *header, extHdr);
                                if (dHdr < rHdr) {
                                    maxJuncPen = std::max(maxJuncPen, rHdr - dHdr);
                                }
                            }
                        }
                        rep.maxLaserInnerPenetrationMm = std::max(rep.maxLaserInnerPenetrationMm, maxJuncPen);
                        if (maxJuncPen > 0.02) {
                            dfmPenalty += 0.40;
                            appendVerifyDiag(rep, QStringLiteral("WARN"), QStringLiteral("DFM_LASER_INNER_WALL_PENETRATION"),
                                QStringLiteral("T%1").arg(branch->id),
                                QStringLiteral("4-axis radial laser notch penetrates inner wall envelope by %1 mm.")
                                    .arg(maxJuncPen, 0, 'f', 3));
                        }
                    } catch (const Standard_Failure&) {
                    }
                }

                std::vector<TopoDS_Shape> obstacles;
                for (const auto& b : activeBodies) {
                    if (!b.shape.IsNull()) obstacles.push_back(b.shape);
                }
                for (std::size_t k = 0; k < visibleTubes.size(); ++k) {
                    if (k != i && k != j && !visibleTubes[k]->activeShape().IsNull()) {
                        obstacles.push_back(visibleTubes[k]->activeShape());
                    }
                }
                for (const auto& sp : ws.sheetMetalAssembly().parts()) {
                    if (!sp.foldedShape.IsNull()) obstacles.push_back(sp.foldedShape);
                }
                const auto tigRep = TubeCore::TigTorchClearanceChecker::checkJunction(
                    *branch, *header, stlClearCtx ? &(*stlClearCtx) : nullptr, obstacles,
                    TubeCore::TigTorchSpec{}, &junc.junctionPoint);
                bool isClassAJunc = false;
                const int maxBlockedForJunc = effectiveMaxTigBlockedPoints(*branch, *header, opts, &isClassAJunc);
                if (tigRep.valid && tigRep.blockedCount > maxBlockedForJunc) {
                    ++rep.tigBlockedJunctionCount;
                    dfmPenalty += 0.45;
                    appendVerifyDiag(rep, QStringLiteral("WARN"), QStringLiteral("DFM_TIG_TORCH_BLOCKED"),
                        QStringLiteral("T%1_T%2").arg(branch->id).arg(header->id),
                        QStringLiteral("TIG torch blocked at %1 / %2 weld seam points (%3 limit: %4).")
                            .arg(tigRep.blockedCount).arg(tigRep.totalPoints)
                            .arg(isClassAJunc ? QStringLiteral("Class-A 360") : QStringLiteral("Class-B"))
                            .arg(maxBlockedForJunc),
                        QJsonObject{{QStringLiteral("blockedCount"), tigRep.blockedCount},
                                    {QStringLiteral("totalPoints"), tigRep.totalPoints},
                                    {QStringLiteral("maxAllowedBlocked"), maxBlockedForJunc},
                                    {QStringLiteral("structuralClass"), isClassAJunc ? QStringLiteral("ClassA") : QStringLiteral("ClassB")}});
                }
            }
        }
    }

    // DFM Oracle 3: StlCollisionClearanceMap (Adaptive 2-Pass: coarse 6.0mm -> fine <= 2.0mm in < 12mm zone)
    if (opts.checkStlClearance && stlClearCtx.has_value() && !allCandidateShapes.empty()) {
        dfmPenalty += evaluateAdaptiveStlClearance(allCandidateShapes, *stlClearCtx, opts, rep);
    }

    // DFM Oracle 4a: VirtualWrenchClearanceChecker (DIN 3124 socket envelope — HoleWizard + all cylindrical bolt holes)
    std::vector<TopoDS_Shape> wrenchObstacles;
    bool wrenchObstaclesPrepared = false;
    auto ensureWrenchObstacles = [&]() {
        if (wrenchObstaclesPrepared) return;
        wrenchObstaclesPrepared = true;
        auto pushPreMeshed = [&](const TopoDS_Shape& src) {
            if (src.IsNull()) return;
            try {
                BRepBuilderAPI_Copy copy(src, Standard_True);
                if (copy.IsDone() && !copy.Shape().IsNull()) {
                    TopoDS_Shape meshed = copy.Shape();
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
                    constexpr Standard_Boolean kMeshParallel = Standard_False;
#else
                    constexpr Standard_Boolean kMeshParallel = Standard_True;
#endif
                    BRepMesh_IncrementalMesh mesher(meshed, 0.10, Standard_False, 0.5, kMeshParallel);
                    wrenchObstacles.push_back(mesher.IsDone() ? meshed : src);
                    return;
                }
            } catch (const Standard_Failure&) {}
            wrenchObstacles.push_back(src);
        };
        for (const auto& b : activeBodies) pushPreMeshed(b.shape);
        for (const auto* tm : visibleTubes) pushPreMeshed(tm->activeShape());
        for (const auto& sp : ws.sheetMetalAssembly().parts()) pushPreMeshed(sp.foldedShape);
    };

    std::vector<CheckedBoltHoleEntry> holeWizardChecked;
    for (const Model::IFeature* feat : part.features()) {
        if (!feat || feat->isSuppressed() || part.isFeatureRolledBack(feat->id())) continue;
        const auto* hw = dynamic_cast<const Model::HoleWizardFeature*>(feat);
        if (!hw || !hw->isValid()) continue;

        ensureWrenchObstacles();
        const Eigen::Vector3d outwardAxis = -hw->holeAxis();
        double recessDepthMm = 0.0;
        if (const auto* bspec = Model::lookupMetricBoltSpec(hw->boltSize())) {
            if (hw->holeType() == Model::HoleType::Countersink) {
                const double halfAngRad = 0.5 * std::clamp(bspec->csinkAngleDeg, 30.0, 150.0) * (3.14159265358979323846 / 180.0);
                const double dDiff = std::max(0.0, bspec->csinkDiaMm - hw->effectiveHoleDiameterMm());
                recessDepthMm = 0.5 * dDiff / std::max(0.1, std::tan(halfAngRad));
            } else if (hw->holeType() == Model::HoleType::Counterbore) {
                recessDepthMm = std::max(0.0, bspec->cboreDepthMm);
            }
        }
        for (const auto& pt : hw->entryPoints()) {
            holeWizardChecked.push_back({pt, outwardAxis, hw->depth(), hw->isThroughAll(), recessDepthMm});
            const auto wrep = Model::VirtualWrenchClearanceChecker::check(
                pt, outwardAxis, hw->socketClearanceRadiusMm(), hw->socketLength(),
                stlWrenchTarget ? &(*stlWrenchTarget) : nullptr, wrenchObstacles);
            if (!wrep.clear) {
                ++rep.wrenchCollisionCount;
                dfmPenalty += 0.55;
                appendVerifyDiag(rep, QStringLiteral("WARN"), QStringLiteral("DFM_WRENCH_COLLISION"),
                    QStringLiteral("Feature_%1").arg(hw->id()), wrep.diagnosticMessage);
            }
        }
    }

    if (opts.checkAllCylindricalBoltHoles && (!activeBodies.empty() || !ws.sheetMetalAssembly().empty())) {
        bool anyCylFaceInBodies = false;
        for (const auto& b : activeBodies) {
            if (b.shape.IsNull()) continue;
            for (TopExp_Explorer fExp(b.shape, TopAbs_FACE); fExp.More() && !anyCylFaceInBodies; fExp.Next()) {
                try {
                    BRepAdaptor_Surface s(TopoDS::Face(fExp.Current()), Standard_False);
                    if (s.GetType() == GeomAbs_Cylinder) anyCylFaceInBodies = true;
                } catch (const Standard_Failure&) {}
            }
            if (anyCylFaceInBodies) break;
        }
        if (anyCylFaceInBodies || !ws.sheetMetalAssembly().empty()) {
            ensureWrenchObstacles();
        }
        if (anyCylFaceInBodies) {
            dfmPenalty += evaluateUniversalCylindricalBoltHoles(
                activeBodies, holeWizardChecked,
                stlWrenchTarget ? &(*stlWrenchTarget) : nullptr, wrenchObstacles, rep);
        }
        if (!ws.sheetMetalAssembly().empty()) {
            std::vector<Model::SolidBodyRecord> sheetBodies;
            sheetBodies.reserve(ws.sheetMetalAssembly().parts().size());
            for (const auto& sp : ws.sheetMetalAssembly().parts()) {
                if (sp.foldedShape.IsNull()) continue;
                Model::SolidBodyRecord rec;
                rec.bodyId = sp.id;
                rec.name = sp.name;
                rec.shape = sp.foldedShape;
                sheetBodies.push_back(std::move(rec));
            }
            if (!sheetBodies.empty()) {
                dfmPenalty += evaluateUniversalCylindricalBoltHoles(
                    sheetBodies, holeWizardChecked,
                    stlWrenchTarget ? &(*stlWrenchTarget) : nullptr, wrenchObstacles, rep, QStringLiteral("SM"));
            }
            for (const auto& sp : ws.sheetMetalAssembly().parts()) {
                if (sp.foldedShape.IsNull()) continue;
                const double T = std::max(0.1, sp.activeRule.thicknessMm);
                for (const auto& fn : sp.flangeTree) {
                    const auto nRaw = fn.localPlane.normal().normalized();
                    const Eigen::Vector3d n(nRaw.x(), nRaw.y(), nRaw.z());
                    if (!n.allFinite() || n.norm() < 0.5) continue;
                    for (const auto& op : fn.openings2D) {
                        if (op.kind != SheetMetalCore::CutOpeningKind::Circle || op.radiusMm <= 0.1) continue;
                        const double diaMm = 2.0 * op.radiusMm;
                        const Model::MetricBoltSpec* spec = nullptr;
                        double bestDiff = 0.55001;
                        for (const auto& cand : Model::metricBoltCatalog()) {
                            if (cand.nominalDiaMm < 4.9 || cand.nominalDiaMm > 16.1) continue;
                            const double d = std::min(std::abs(diaMm - cand.clearanceDiaMm), std::abs(diaMm - cand.nominalDiaMm));
                            if (d <= bestDiff) { bestDiff = d; spec = &cand; }
                        }
                        if (!spec) continue;
                        const auto c3 = fn.localPlane.toWorld3D(op.center.x, op.center.y);
                        const Eigen::Vector3d basePt(c3.x(), c3.y(), c3.z());
                        const double sockR = 0.5 * spec->din3124SocketOdMm + 2.0;
                        const std::array<std::pair<Eigen::Vector3d, Eigen::Vector3d>, 2> ends = {{
                            {basePt + T * n,  n},
                            {basePt,         -n}
                        }};
                        int blocked = 0;
                        bool anyBodyHit = false;
                        QString firstMsg;
                        for (const auto& [entryPt, outDir] : ends) {
                            const auto wrep = Model::VirtualWrenchClearanceChecker::check(
                                entryPt, outDir, sockR, 50.0,
                                stlWrenchTarget ? &(*stlWrenchTarget) : nullptr, wrenchObstacles);
                            if (!wrep.clear) {
                                ++blocked;
                                if (wrep.bodyCollision) anyBodyHit = true;
                                if (firstMsg.isEmpty()) firstMsg = wrep.diagnosticMessage;
                            }
                        }
                        if (anyBodyHit || blocked == 2) {
                            ++rep.wrenchCollisionCount;
                            dfmPenalty += 0.55;
                            appendVerifyDiag(
                                rep, QStringLiteral("WARN"), QStringLiteral("DFM_WRENCH_COLLISION"),
                                QStringLiteral("SM%1").arg(sp.id),
                                QStringLiteral("Sheet metal DIN 3124 (%1) socket blocked on circular bolt hole: %2")
                                    .arg(QLatin1String(spec->name), firstMsg));
                        }
                    }
                }
            }
        }
    }

    // DFM Oracle 5: FlatPlateDxfExporter (1:1 Laser Flat Plate Verification)
    if (opts.expectFlatPlate) {
        if (activeBodies.empty()) {
            rep.flatPlateValid = false;
            dfmPenalty += 0.50;
            appendVerifyDiag(rep, QStringLiteral("WARN"), QStringLiteral("DFM_NO_FLAT_PLATE_BODY"),
                QStringLiteral("FlatPlate"), QStringLiteral("No active solid body available for flat plate DXF check."));
        } else {
            for (const auto& b : activeBodies) {
                const auto dxfRep = Model::FlatPlateDxfExporter::exportShapeToDxfBytes(b.shape);
                if (!dxfRep.success) {
                    rep.flatPlateValid = false;
                    dfmPenalty += 0.55;
                    appendVerifyDiag(rep, QStringLiteral("WARN"),
                        dxfRep.errorCode.isEmpty() ? QStringLiteral("ERR_NOT_A_FLAT_PLATE") : dxfRep.errorCode,
                        QStringLiteral("B%1").arg(b.bodyId), dxfRep.errorMessage);
                } else {
                    rep.flatPlateThicknessMm = dxfRep.thicknessMm;
                }
            }
        }
    }
    // DFM Oracle 6 & 7: AI Co-Pilot v2 EndCap & Cut-List / DEC-SC-004 Oracles (E13-safe)
    dfmPenalty += evaluateEndCapAndCutListOracles(ws, activeBodies, visibleTubes, rep);
    return dfmPenalty;
}

} // namespace TubeCAD::Workspace::detail
