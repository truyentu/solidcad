#pragma once

#include "StepBRepImporter.h"
#include "StepTubeBRepAnalyzer.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace TubeCAD::Import {

struct StepOnlyUnfoldOptions {
    bool writeStep = true;
    bool writeReport = true;
    int sampleCountPerEdge = 24;
};

struct StepOnlyUnfoldResult {
    bool success = false;
    TopoDS_Shape straightShape;
    QString errorMessage;
    QString outputStepPath;
    QString outputReportPath;
    StepImportReport importReport;
    StepTubeAnalysisReport analysisReport;
    bool camSafe = false;
    int camSafeFaceCount = 0;
    int camSafeCylindricalSurfaceCount = 0;
    QJsonArray camSafeSideHoleDiagnostics;
    QStringList warnings;
    QJsonObject toJson() const;
};

class StepOnlyTubeUnfolder {
public:
    StepOnlyUnfoldResult unfold(const QString& inputStepPath,
                                const QString& outputFolder,
                                const StepOnlyUnfoldOptions& options = {}) const;
};

} // namespace TubeCAD::Import
