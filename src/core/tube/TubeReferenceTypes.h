#pragma once

#include <QString>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <vector>

namespace TubeCAD::Tube {

enum class ReferenceSegmentType {
    Line,
    Arc
};

struct ReferenceSegment {
    ReferenceSegmentType type = ReferenceSegmentType::Line;
    gp_Pnt startPoint;
    gp_Pnt endPoint;
    gp_Dir startTangent;
    gp_Dir endTangent;
    double lengthMm = 0.0;
    double sStartMm = 0.0;
    double sEndMm = 0.0;

    gp_Pnt bendCenter;
    gp_Dir bendPlaneNormal;
    double clrMm = 0.0;
    double signedSweepRad = 0.0;

    std::vector<int> sourceFaceIndices;
};

struct TubeDatum {
    int datumEndIndex = 0;
    gp_Pnt origin;
    gp_Dir feedDirection;
    gp_Dir angularZero;
    gp_Dir angularPositive;
    QString angularZeroSource;
    double allowedOverhangStartMm = 0.0;
    double allowedOverhangEndMm = 0.0;
    bool ybcExportable = false;
};

} // namespace TubeCAD::Tube
