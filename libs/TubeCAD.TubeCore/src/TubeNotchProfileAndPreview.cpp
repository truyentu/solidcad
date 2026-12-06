// libs/TubeCAD.TubeCore/src/TubeNotchProfileAndPreview.cpp
#include <TubeCAD/TubeCore/TubeNotchProfileAndPreview.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>

namespace TubeCAD::TubeCore {

bool TubeNotchProfileAndPreview::requiresBoxOdFallback(
    const TubeFrameMember& branch,
    const TubeFrameMember& header,
    const NotchRequest& request) noexcept
{
    return request.type == NotchType::Cope &&
           request.wallMode == LaserWallMode::InnerDiameter &&
           (branch.isBoxSection() || header.isBoxSection());
}

NotchPreviewResult TubeNotchProfileAndPreview::buildNotchPreview(
    const TubeFrameMember& branch,
    const TubeFrameMember& header,
    const NotchRequest& request)
{
    NotchPreviewResult out;
    if (branch.activeShape().IsNull() || header.activeShape().IsNull()) {
        out.errorCode = QStringLiteral("ERR_INVALID_SHAPE");
        out.notice = QStringLiteral("Branch or header tube shape is empty.");
        return out;
    }

    NotchRequest effReq = request;
    if (requiresBoxOdFallback(branch, header, request)) {
        effReq.wallMode = LaserWallMode::OuterDiameter;
        out.autoSwitchedBoxOd = true;
        out.notice = QStringLiteral("SHS/RHS box section: auto-switched from Laser ID to Box OD Cope.");
    }

    const NotchResult nr = TubeNotchEngine::applyNotchToShape(
        branch, branch.activeShape(), header, effReq, &branch.activeShapeHistory());
    if (!nr.success || nr.notchedShape.IsNull()) {
        out.errorCode = nr.errorCode;
        out.notice = nr.diagnosticMessage;
        return out;
    }

    out.ok = true;
    out.keptBranchShape = nr.notchedShape;
    out.headerShape = header.activeShape();
    out.intersectionAngleDeg = nr.intersectionAngleDeg;
    if (out.notice.isEmpty()) out.notice = nr.diagnosticMessage;

    // Safely compute removed waste solid = branchBefore - keptBranch for crimson preview
    try {
        BRepBuilderAPI_Copy beforeCopy(branch.activeShape(), Standard_True);
        BRepBuilderAPI_Copy keptCopy(nr.notchedShape, Standard_True);
        if (beforeCopy.IsDone() && keptCopy.IsDone()) {
            BRepAlgoAPI_Cut wasteCut(beforeCopy.Shape(), keptCopy.Shape());
            wasteCut.SetFuzzyValue(1e-3);
            wasteCut.SetNonDestructive(Standard_True);
            wasteCut.Build();
            if (wasteCut.IsDone() && !wasteCut.Shape().IsNull() &&
                TopExp_Explorer(wasteCut.Shape(), TopAbs_SOLID).More() &&
                TubeSolidBuilder::computeSolidVolumeMm3(wasteCut.Shape()) > 1.0) {
                out.removedWasteShape = wasteCut.Shape();
            }
        }
    } catch (const Standard_Failure&) {
        out.removedWasteShape.Nullify();
    }
    return out;
}

} // namespace TubeCAD::TubeCore
