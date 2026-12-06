// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeNotchProfileAndPreview.h
// Layer-2 2-Click Notch live preview (kept branch + header + red removed waste) & Box SHS/RHS OD fallback (D3).
#pragma once

#include <TubeCAD/TubeCore/TubeNotchEngine.h>

#include <QString>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::TubeCore {

struct NotchPreviewResult {
    bool ok = false;
    bool autoSwitchedBoxOd = false;
    QString notice;
    QString errorCode;
    TopoDS_Shape keptBranchShape;
    TopoDS_Shape headerShape;
    TopoDS_Shape removedWasteShape;
    double intersectionAngleDeg = 0.0;
};

class TubeNotchProfileAndPreview {
public:
    static bool requiresBoxOdFallback(
        const TubeFrameMember& branch,
        const TubeFrameMember& header,
        const NotchRequest& request) noexcept;

    static NotchPreviewResult buildNotchPreview(
        const TubeFrameMember& branch,
        const TubeFrameMember& header,
        const NotchRequest& request);
};

} // namespace TubeCAD::TubeCore
