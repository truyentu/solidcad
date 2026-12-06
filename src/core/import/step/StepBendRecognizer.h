#pragma once

#include <core/tube/ToleranceProfile.h>

#include <TopoDS_Face.hxx>
#include <gp_Ax1.hxx>
#include <gp_Pnt.hxx>

#include <vector>

namespace TubeCAD::Import {

enum class TubePrimitiveKind {
    StraightOd,
    BendOd,
    Rejected
};

struct TubePrimitive {
    TubePrimitiveKind kind = TubePrimitiveKind::Rejected;
    int faceIndex = -1;
    TopoDS_Face face;
    double odRadiusMm = 0.0;
    gp_Ax1 axis;
    gp_Pnt bendCenter;
    double clrMm = 0.0;
    double uMin = 0.0;
    double uMax = 0.0;
    QString rejectionReason;
};

struct TubeRecognitionResult {
    double outerRadiusMm = 0.0;
    std::vector<TubePrimitive> odPrimitives;
    std::vector<TubePrimitive> rejected;
    bool success = false;
    QString errorMessage;
    QStringList warnings;
};

class StepBendRecognizer {
public:
    TubeRecognitionResult recognize(
        const TopoDS_Shape& shape,
        const TubeCAD::Tube::ToleranceProfile& tol) const;
};

} // namespace TubeCAD::Import
