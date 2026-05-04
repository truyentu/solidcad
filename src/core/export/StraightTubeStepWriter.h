#pragma once

#include "StraightExportTypes.h"

namespace TubeCAD::Export {

class StraightTubeStepWriter {
public:
    bool writeStep(const TopoDS_Shape& tubeShape,
                   const std::vector<TopoDS_Shape>& markerShapes,
                   const QString& path,
                   bool includeAnnotations,
                   QStringList& warnings) const;
    bool writeStl(const TopoDS_Shape& tubeShape, const QString& path, QString& errorMessage) const;
    bool writeReport(const StraightTubeReport& report, const QString& path, QString& errorMessage) const;
};

}
