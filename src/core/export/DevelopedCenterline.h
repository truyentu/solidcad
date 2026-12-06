#pragma once

#include "StraightExportTypes.h"

#include <core/occt/RollCageProject.h>
#include <core/occt/TubeBuilder.h>

#include <optional>
#include <vector>

namespace TubeCAD::Export {

struct DevelopedSegment {
    DevelopedSegmentType type = DevelopedSegmentType::Line;
    double sStartMm = 0;
    double sEndMm = 0;
    double lengthMm = 0;
    gp_Pnt p1;
    gp_Pnt p2;
    gp_Pnt p3;
    gp_Pnt center;
    gp_Dir arcNormal{0, 0, 1};
    double radiusMm = 0;
    double signedSweepRad = 0;
    TubeFrame startFrame;
    TubeFrame endFrame;
};

class DevelopedCenterline {
public:
    bool buildFromTube(const TubeMember& tube);
    bool buildFromSegments(const std::vector<CenterlineSegment>& segments);

    double totalLengthMm() const { return m_totalLengthMm; }
    const std::vector<DevelopedSegment>& segments() const { return m_segments; }
    const std::vector<BendZone>& bendZones() const { return m_bendZones; }

    std::optional<gp_Pnt> pointAt(double sMm) const;
    std::optional<TubeFrame> frameAt(double sMm) const;
    // Caller truyền budget của đúng đầu ống; chỉ ngoại suy support line.
    std::optional<gp_Pnt> pointAt(double sMm, double allowedOverhangMm) const;
    std::optional<TubeFrame> frameAt(double sMm, double allowedOverhangMm) const;
    std::optional<double> projectPointToS(const gp_Pnt& point) const;

private:
    bool appendLine(const CenterlineSegment& s);
    bool appendArc(const CenterlineSegment& s);
    double arcSweepThroughMidpoint(const CenterlineSegment& s) const;

    std::vector<DevelopedSegment> m_segments;
    std::vector<BendZone> m_bendZones;
    double m_totalLengthMm = 0;
};

} // namespace TubeCAD::Export
