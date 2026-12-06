// libs/TubeCAD.TubeCore/src/AutoNotchSolver.cpp
#include <TubeCAD/TubeCore/AutoNotchSolver.h>
#include "TubeNotchRadialMath.h"

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <Bnd_Box.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace TubeCAD::TubeCore {

namespace {

struct MemberAabb {
    double xMin = 0.0, yMin = 0.0, zMin = 0.0;
    double xMax = 0.0, yMax = 0.0, zMax = 0.0;
    bool valid = false;
};

MemberAabb computeMemberAabb(const TopoDS_Shape& shape)
{
    MemberAabb box;
    if (shape.IsNull()) return box;
    try {
        Bnd_Box bnd;
        BRepBndLib::Add(shape, bnd);
        if (!bnd.IsVoid()) {
            bnd.Get(box.xMin, box.yMin, box.zMin, box.xMax, box.yMax, box.zMax);
            box.valid = true;
        }
    } catch (const Standard_Failure&) {
        box.valid = false;
    }
    return box;
}

bool aabbOverlapsExpanded(const MemberAabb& a, const MemberAabb& b, double pad) noexcept
{
    if (!a.valid || !b.valid) return true;
    return (a.xMax + pad >= b.xMin) && (b.xMax + pad >= a.xMin) &&
           (a.yMax + pad >= b.yMin) && (b.yMax + pad >= a.yMin) &&
           (a.zMax + pad >= b.zMin) && (b.zMax + pad >= a.zMin);
}

struct ClassifiedJunction {
    int branchId = 0;
    int headerId = 0;
    NotchType notchType = NotchType::Cope;
    QString priorityReason;
    bool warning = false;
    double angleDeg = 0.0;
    Eigen::Vector3d junctionPoint = Eigen::Vector3d::Zero();
};

bool lookupFlipOverride(
    const std::map<std::pair<int, int>, bool>& overrides,
    int branchId,
    int headerId)
{
    const auto itDirect = overrides.find({branchId, headerId});
    if (itDirect != overrides.end()) {
        return itDirect->second;
    }
    const auto itReverse = overrides.find({headerId, branchId});
    if (itReverse != overrides.end()) {
        return itReverse->second;
    }
    return false;
}

ClassifiedJunction classifyJunction(
    const TubeFrameMember& a,
    const TubeFrameMember& b,
    const CenterlineJunctionInfo& j)
{
    ClassifiedJunction cj;
    cj.angleDeg = j.intersectionAngleDeg;
    cj.junctionPoint = j.junctionPoint;

    const int rankA = tubeRolePriorityRank(a.role());
    const int rankB = tubeRolePriorityRank(b.role());

    // Priority 1: Role (MainHoop > APillarHalo > DoorBar/CrossBar > GussetBrace > Custom)
    if (rankA != rankB) {
        if (rankA < rankB) {
            cj.headerId = a.id;
            cj.branchId = b.id;
        } else {
            cj.headerId = b.id;
            cj.branchId = a.id;
        }
        cj.notchType = NotchType::Cope;
        cj.priorityReason = QStringLiteral("Role");
        return cj;
    }

    // Priority 2: Topology (ending tube within 1.5*R is Branch; continuous tube is Header)
    const bool aEndsNear =
        detail::memberHasFreeEndNear(a, j.pointOnA, 1.5) ||
        detail::memberHasFreeEndNear(a, j.junctionPoint, 1.5);
    const bool bEndsNear =
        detail::memberHasFreeEndNear(b, j.pointOnB, 1.5) ||
        detail::memberHasFreeEndNear(b, j.junctionPoint, 1.5);

    if (aEndsNear && !bEndsNear) {
        cj.branchId = a.id;
        cj.headerId = b.id;
        cj.notchType = NotchType::Cope;
        cj.priorityReason = QStringLiteral("Topology");
        return cj;
    }
    if (bEndsNear && !aEndsNear) {
        cj.branchId = b.id;
        cj.headerId = a.id;
        cj.notchType = NotchType::Cope;
        cj.priorityReason = QStringLiteral("Topology");
        return cj;
    }

    // Priority 3: Geometry (larger OD / box span is Header; equal size ending pair -> Miter)
    const auto effectiveSpanMm = [](const TubeFrameMember& m) {
        return m.isBoxSection()
            ? std::max(m.cutWeldSpec.sectionWidthMm, m.cutWeldSpec.sectionHeightMm)
            : m.outerDiameterMm();
    };
    const double odDiff = effectiveSpanMm(a) - effectiveSpanMm(b);
    if (std::abs(odDiff) > 0.5) {
        if (odDiff > 0.0) {
            cj.headerId = a.id;
            cj.branchId = b.id;
        } else {
            cj.headerId = b.id;
            cj.branchId = a.id;
        }
        cj.notchType = NotchType::Cope;
        cj.priorityReason = QStringLiteral("GeometryOD");
        return cj;
    }

    if (aEndsNear && bEndsNear) {
        cj.branchId = a.id;
        cj.headerId = b.id;
        cj.notchType = NotchType::Miter;
        cj.priorityReason = QStringLiteral("GeometryMiter");
        return cj;
    }

    // Both continuous and equal OD: deterministic ID tie-break with warning.
    if (a.id < b.id) {
        cj.headerId = a.id;
        cj.branchId = b.id;
    } else {
        cj.headerId = b.id;
        cj.branchId = a.id;
    }
    cj.notchType = NotchType::Cope;
    cj.priorityReason = QStringLiteral("GeometryTieBreak");
    cj.warning = true;
    return cj;
}

} // namespace

AutoNotchReport AutoNotchSolver::solve(
    TubeFrameAssembly& assembly,
    const AutoNotchOptions& options)
{
    AutoNotchReport report;
    assembly.clearAllNotches();

    std::vector<int> memberIds;
    memberIds.reserve(assembly.members().size());
    std::map<int, TopoDS_Shape> workingShapes;
    std::map<int, Model::FeatureShapeHistory> workingHistories;

    for (const TubeFrameMember& m : assembly.members()) {
        memberIds.push_back(m.id);
    }

    std::map<int, MemberAabb> memberBounds;
    for (int id : memberIds) {
        TubeFrameMember* m = assembly.member(id);
        if (!m) continue;
        if (m->rawShape.IsNull()) {
            assembly.rebuildMember(id);
        }
        if (!m->rawShape.IsNull()) {
            try {
                BRepBuilderAPI_Copy copy(m->rawShape, Standard_True);
                if (copy.IsDone() && !copy.Shape().IsNull()) {
                    workingShapes[id] = copy.Shape();
                    workingHistories[id].propagateAcrossCopy(m->rawShape, &m->rawShapeHistory, workingShapes[id]);
                    memberBounds[id] = computeMemberAabb(workingShapes[id]);
                }
            } catch (const Standard_Failure&) {
                continue;
            }
        }
    }

    const double safeWeldGap = std::max(0.0, std::isfinite(options.weldGapMm) ? options.weldGapMm : 0.0);
    const double safeProxTol = std::max(0.0, std::isfinite(options.proximityToleranceMm) ? options.proximityToleranceMm : 0.0);
    const double broadphasePad = std::max(safeWeldGap, safeProxTol) + 1.0;

    std::vector<ClassifiedJunction> planned;
    std::vector<AutoNotchJunctionRecord> nearMissWarnings;
    for (std::size_t i = 0; i < memberIds.size(); ++i) {
        const TubeFrameMember* a = assembly.member(memberIds[i]);
        if (!a || workingShapes.find(a->id) == workingShapes.end()) continue;

        for (std::size_t j = i + 1; j < memberIds.size(); ++j) {
            const TubeFrameMember* b = assembly.member(memberIds[j]);
            if (!b || workingShapes.find(b->id) == workingShapes.end()) continue;

            if (!aabbOverlapsExpanded(memberBounds[a->id], memberBounds[b->id], broadphasePad)) {
                continue;
            }

            const double rSum = a->boundingRadiusMm() + b->boundingRadiusMm();
            const double cutMaxDist = rSum + safeWeldGap - 1e-4;
            const double searchMaxDist = rSum + std::max(safeWeldGap, safeProxTol) - 1e-4;
            const std::vector<CenterlineJunctionInfo> hits =
                TubeNotchEngine::findJunctions(*a, *b, searchMaxDist);

            for (const CenterlineJunctionInfo& hit : hits) {
                if (hit.distanceMm <= cutMaxDist) {
                    planned.push_back(classifyJunction(*a, *b, hit));
                } else if (safeProxTol > safeWeldGap + 1e-6) {
                    const ClassifiedJunction cj = classifyJunction(*a, *b, hit);
                    const double airGapMm = std::max(0.0, hit.distanceMm - rSum);
                    AutoNotchJunctionRecord warnRec;
                    warnRec.branchId = cj.branchId;
                    warnRec.headerId = cj.headerId;
                    warnRec.resolvedType = cj.notchType;
                    warnRec.priorityReason = cj.priorityReason;
                    warnRec.success = false;
                    warnRec.warning = true;
                    warnRec.errorCode = QStringLiteral("WARN_NEAR_MISS_GAP");
                    warnRec.message = QStringLiteral("Near-miss gap of %1 mm between #%2 and #%3 (within %4 mm tolerance).")
                        .arg(airGapMm, 0, 'f', 2).arg(cj.branchId).arg(cj.headerId).arg(safeProxTol, 0, 'f', 1);
                    warnRec.angleDeg = cj.angleDeg;
                    warnRec.junctionPoint = cj.junctionPoint;
                    nearMissWarnings.push_back(std::move(warnRec));
                }
            }
        }
    }

    report.totalJunctions = static_cast<int>(planned.size());
    report.junctions.reserve(planned.size() + nearMissWarnings.size());

    for (const ClassifiedJunction& item : planned) {
        AutoNotchJunctionRecord rec;
        rec.branchId = item.branchId;
        rec.headerId = item.headerId;
        rec.resolvedType = item.notchType;
        rec.priorityReason = item.priorityReason;
        rec.warning = item.warning;
        rec.angleDeg = item.angleDeg;
        rec.junctionPoint = item.junctionPoint;

        const TubeFrameMember* branch = assembly.member(item.branchId);
        const TubeFrameMember* header = assembly.member(item.headerId);
        if (!branch || !header) {
            rec.success = false;
            rec.errorCode = QStringLiteral("ERR_INVALID_MEMBERS");
            rec.message = QStringLiteral("Missing member during Auto-Notch execution.");
            ++report.failed;
            report.junctions.push_back(rec);
            continue;
        }

        const bool flip = lookupFlipOverride(options.flipOverrides, item.branchId, item.headerId);

        NotchRequest req;
        req.branchId = item.branchId;
        req.headerId = item.headerId;
        req.type = item.notchType;
        req.wallMode = options.wallMode;
        req.weldGapMm = options.weldGapMm;
        req.flipKeepSide = flip;
        req.hasJunctionHint = true;
        req.junctionHint = item.junctionPoint;

        const NotchResult primaryRes = TubeNotchEngine::applyNotchToShape(
            *branch, workingShapes[item.branchId], *header, req, &workingHistories[item.branchId]);

        if (!primaryRes.success) {
            rec.success = false;
            rec.errorCode = primaryRes.errorCode;
            rec.message = primaryRes.diagnosticMessage;
            ++report.failed;
            report.junctions.push_back(rec);
            continue;
        }

        if (item.notchType == NotchType::Miter) {
            // Miter trims BOTH meeting ends symmetrically (including flipKeepSide override).
            NotchRequest revReq = req;
            revReq.branchId = item.headerId;
            revReq.headerId = item.branchId;
            revReq.flipKeepSide = flip;

            const NotchResult secondRes = TubeNotchEngine::applyNotchToShape(
                *header, workingShapes[item.headerId], *branch, revReq, &workingHistories[item.headerId]);
            if (!secondRes.success) {
                rec.success = false;
                rec.errorCode = secondRes.errorCode;
                rec.message = QStringLiteral("Secondary miter cut failed: %1").arg(secondRes.diagnosticMessage);
                ++report.failed;
                report.junctions.push_back(rec);
                continue;
            }
            workingShapes[item.branchId] = primaryRes.notchedShape;
            workingHistories[item.branchId] = primaryRes.shapeHistory;
            workingShapes[item.headerId] = secondRes.notchedShape;
            workingHistories[item.headerId] = secondRes.shapeHistory;
            assembly.setNotchedShape(item.branchId, primaryRes.notchedShape, &primaryRes.shapeHistory);
            assembly.setNotchedShape(item.headerId, secondRes.notchedShape, &secondRes.shapeHistory);
        } else {
            workingShapes[item.branchId] = primaryRes.notchedShape;
            workingHistories[item.branchId] = primaryRes.shapeHistory;
            assembly.setNotchedShape(item.branchId, primaryRes.notchedShape, &primaryRes.shapeHistory);
        }

        // B4-05 / D4: Record persistent parametric NotchJointSpec for automatic replay on Edit Tube.
        NotchJointSpec jSpec;
        jSpec.branchMemberId = item.branchId;
        jSpec.headerMemberId = item.headerId;
        jSpec.mode = (item.notchType == NotchType::Miter)
            ? NotchJointMode::Miter
            : (options.wallMode == LaserWallMode::OuterDiameter ? NotchJointMode::CopeLaserOd : NotchJointMode::CopeLaserId);
        jSpec.weldGapMm = safeWeldGap;
        jSpec.flipSide = flip;
        jSpec.valid = true;
        jSpec.diagnostic = primaryRes.diagnosticMessage;
        jSpec.junctionPointWorld = primaryRes.junctionPoint.allFinite() ? primaryRes.junctionPoint : item.junctionPoint;
        assembly.addOrUpdateNotchJoint(jSpec);

        rec.success = true;
        rec.message = primaryRes.diagnosticMessage;
        ++report.succeeded;
        if (rec.warning) {
            ++report.warnings;
        }
        report.junctions.push_back(rec);
    }

    for (AutoNotchJunctionRecord& warnRec : nearMissWarnings) {
        ++report.warnings;
        report.junctions.push_back(std::move(warnRec));
    }

    // E6: Preserve & replay persistent Tab & Slot cuts on tubes after Auto-Notch rebuilds notched shapes.
    for (const TubeSlotCutSpec& sc : assembly.slotCuts()) {
        const TubeFrameMember* target = assembly.member(sc.targetMemberId);
        if (!target || target->activeShape().IsNull() || sc.slotToolShape.IsNull()) continue;
        try {
            BRepAlgoAPI_Cut cutter(target->activeShape(), sc.slotToolShape);
            cutter.SetFuzzyValue(1e-4);
            cutter.Build();
            if (cutter.IsDone() && !cutter.Shape().IsNull() &&
                TopExp_Explorer(cutter.Shape(), TopAbs_SOLID).More() &&
                BRepCheck_Analyzer(cutter.Shape()).IsValid() == Standard_True) {
                assembly.setNotchedShape(target->id, cutter.Shape());
            }
        } catch (const Standard_Failure&) {
        }
    }

    return report;
}

} // namespace TubeCAD::TubeCore
