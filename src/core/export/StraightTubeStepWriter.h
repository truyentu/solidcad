#pragma once

#include "StraightExportTypes.h"

namespace TubeCAD::Export {

struct StepWriteSettings {
    QString schema = QStringLiteral("AP214IS");
    QString unit = QStringLiteral("MM");
    int precisionMode = 2;
    double precisionValue = 1.0e-5;

    QJsonObject toJson() const;
};

class StraightTubeStepWriter {
public:
    bool writeStep(const TopoDS_Shape& tubeShape,
                   const std::vector<TopoDS_Shape>& markerShapes,
                   const QString& path,
                   bool includeAnnotations,
                   QStringList& warnings) const;
    bool writeStep(const TopoDS_Shape& tubeShape,
                   const std::vector<TopoDS_Shape>& markerShapes,
                   const QString& path,
                   bool includeAnnotations,
                   const StepWriteSettings& settings,
                   QStringList& warnings) const;
    bool writeStl(const TopoDS_Shape& tubeShape, const QString& path, QString& errorMessage) const;
    bool writeReport(const StraightTubeReport& report, const QString& path, QString& errorMessage) const;
};

}

