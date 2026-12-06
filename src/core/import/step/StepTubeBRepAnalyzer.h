#pragma once

#include <core/export/StraightExportTypes.h>

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Import {

struct StepTubeFaceCandidate {
    int faceIndex = -1;
    QString surfaceType;
    double radiusMm = 0.0;
    double uMin = 0.0;
    double uMax = 0.0;
    double vMin = 0.0;
    double vMax = 0.0;
    int wireCount = 0;
    int innerWireCount = 0;
    bool selectedOd = false;
    QString rejectionReason;
    QJsonObject toJson() const;
};

struct StepTrimLoopPath {
    QString id;
    int sourceFaceIndex = -1;
    int sourceWireIndex = -1;
    bool closed = false;
    std::vector<TubeCAD::Export::MaterialPoint> materialPoints;
    QStringList warnings;
    QJsonObject toJson() const;
};

struct StepTubeAnalysisReport {
    bool success = false;
    QString errorMessage;
    double outerRadiusMm = 0.0;
    double developedLengthMm = 0.0;
    int odFaceCount = 0;
    int trimLoopCount = 0;
    QStringList warnings;
    std::vector<StepTubeFaceCandidate> faceCandidates;
    std::vector<StepTrimLoopPath> trimLoops;
    QJsonObject toJson() const;
};

class StepTubeBRepAnalyzer {
public:
    StepTubeAnalysisReport analyze(const TopoDS_Shape& shape) const;
};

} // namespace TubeCAD::Import
