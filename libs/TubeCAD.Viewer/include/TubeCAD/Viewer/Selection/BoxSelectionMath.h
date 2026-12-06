// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/BoxSelectionMath.h
// Pure Layer-3 math for 2-direction Box Selection (Window L->R vs Crossing R->L) in 2D Sketch & 3D Part.
#pragma once

#include <set>
#include <vector>

namespace TubeCAD::Viewer {

enum class BoxSelectMode {
    WindowContained,   // Left -> Right (Solid Blue): entity must lie completely inside rect
    CrossingIntersect  // Right -> Left (Dashed Green): entity inside OR crossing rect boundary
};

enum class BoxModifierMode {
    Replace,     // No modifier: replace existing selection
    UnionShift,  // Shift: add hits to existing selection
    ToggleCtrl   // Ctrl: toggle each hit in/out of existing selection
};

struct ScreenPt {
    double x = 0.0;
    double y = 0.0;
};

struct ScreenRect {
    double minX = 0.0;
    double minY = 0.0;
    double maxX = 0.0;
    double maxY = 0.0;

    static ScreenRect fromCorners(const ScreenPt& a, const ScreenPt& b);
    double width() const noexcept { return maxX - minX; }
    double height() const noexcept { return maxY - minY; }
    bool isValid() const noexcept { return maxX >= minX && maxY >= minY; }
};

class BoxSelectionMath {
public:
    static BoxSelectMode classifyDirection(double startX, double endX) noexcept;
    static bool exceedsDragThreshold(const ScreenPt& start, const ScreenPt& current, double thresholdPx = 5.0) noexcept;

    static bool pointInRect(const ScreenPt& pt, const ScreenRect& rect) noexcept;
    static bool segmentIntersectsRect(const ScreenPt& a, const ScreenPt& b, const ScreenRect& rect) noexcept;

    static bool segmentMatchesBox(const ScreenPt& a, const ScreenPt& b,
                                  const ScreenRect& rect, BoxSelectMode mode) noexcept;
    static bool polylineMatchesBox(const std::vector<ScreenPt>& pts, bool closed,
                                   const ScreenRect& rect, BoxSelectMode mode) noexcept;
    static bool projectedAabbMatchesBox(const std::vector<ScreenPt>& projectedCorners,
                                        const ScreenRect& rect, BoxSelectMode mode) noexcept;

    static std::set<int> applySelectionModifier(const std::set<int>& existing,
                                                const std::set<int>& hits,
                                                BoxModifierMode mode);
};

} // namespace TubeCAD::Viewer
