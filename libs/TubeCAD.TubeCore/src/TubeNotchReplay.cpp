// libs/TubeCAD.TubeCore/src/TubeNotchReplay.cpp
// Stage B-4 (B4-05 / D4 / F9): Parametric replay of persistent NotchJointSpec and TubeSlotCutSpec records.
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>

#include <algorithm>
#include <unordered_set>

namespace TubeCAD::TubeCore {

void TubeFrameAssembly::recomputeNotchJoints()
{
    if (m_notchJoints.empty() && m_slotCuts.empty()) return;

    std::unordered_set<int> affectedIds;
    for (const auto& j : m_notchJoints) {
        affectedIds.insert(j.branchMemberId);
        affectedIds.insert(j.headerMemberId);
    }
    for (const auto& sc : m_slotCuts) {
        affectedIds.insert(sc.targetMemberId);
    }
    for (int id : affectedIds) {
        clearNotch(id);
    }

    // Pass 1: Replay all parametric notch joints cleanly from rawShape.
    for (NotchJointSpec& j : m_notchJoints) {
        TubeFrameMember* branch = member(j.branchMemberId);
        TubeFrameMember* header = member(j.headerMemberId);
        if (!branch || !header || branch->rawShape.IsNull() || header->rawShape.IsNull()) {
            j.valid = false;
            j.diagnostic = QStringLiteral("Missing branch or header member");
            continue;
        }

        NotchRequest req;
        req.branchId = j.branchMemberId;
        req.headerId = j.headerMemberId;
        req.type = (j.mode == NotchJointMode::Miter) ? NotchType::Miter : NotchType::Cope;
        req.wallMode = (j.mode == NotchJointMode::CopeLaserOd) ? LaserWallMode::OuterDiameter : LaserWallMode::InnerDiameter;
        req.weldGapMm = std::max(0.0, j.weldGapMm);
        req.flipKeepSide = j.flipSide;
        if (j.junctionPointWorld.allFinite() && j.junctionPointWorld.norm() > 1e-6) {
            req.hasJunctionHint = true;
            req.junctionHint = j.junctionPointWorld;
        }

        const NotchResult res = TubeNotchEngine::applyNotchToShape(
            *branch, branch->activeShape(), *header, req, &branch->activeShapeHistory());
        if (!res.success || res.notchedShape.IsNull()) {
            j.valid = false;
            j.diagnostic = res.diagnosticMessage.isEmpty() ? res.errorCode : res.diagnosticMessage;
            continue;
        }

        if (req.type == NotchType::Miter) {
            NotchRequest revReq = req;
            revReq.branchId = j.headerMemberId;
            revReq.headerId = j.branchMemberId;
            const NotchResult revRes = TubeNotchEngine::applyNotchToShape(
                *header, header->activeShape(), *branch, revReq, &header->activeShapeHistory());
            if (revRes.success && !revRes.notchedShape.IsNull()) {
                setNotchedShape(header->id, revRes.notchedShape, &revRes.shapeHistory);
            }
        }

        setNotchedShape(branch->id, res.notchedShape, &res.shapeHistory);
        j.valid = true;
        j.diagnostic = res.diagnosticMessage;
        if (res.junctionPoint.allFinite()) j.junctionPointWorld = res.junctionPoint;
    }

    // Pass 2 (F9): Replay all persistent Tab & Slot cuts on tubes after notch replay.
    for (TubeSlotCutSpec& sc : m_slotCuts) {
        TubeFrameMember* target = member(sc.targetMemberId);
        if (!target || target->activeShape().IsNull() || sc.slotToolShape.IsNull()) {
            sc.valid = false;
            continue;
        }
        try {
            BRepAlgoAPI_Cut cutter(target->activeShape(), sc.slotToolShape);
            cutter.SetFuzzyValue(1e-4);
            cutter.Build();
            if (cutter.IsDone() && !cutter.Shape().IsNull() &&
                TopExp_Explorer(cutter.Shape(), TopAbs_SOLID).More() &&
                BRepCheck_Analyzer(cutter.Shape()).IsValid() == Standard_True) {
                setNotchedShape(target->id, cutter.Shape());
                sc.valid = true;
            } else {
                sc.valid = false;
            }
        } catch (const Standard_Failure&) {
            sc.valid = false;
        }
    }
}

} // namespace TubeCAD::TubeCore
