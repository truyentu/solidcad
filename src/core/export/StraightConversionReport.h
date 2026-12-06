#pragma once

#include "StraightSurfaceService.h"
#include "StraightTubeStepWriter.h"

#include <QJsonObject>

namespace TubeCAD::Export {

struct ReImportCheck {
    bool attempted = false;
    bool succeeded = false;
    double radiusDeviationMm = 0.0;
    double maxBoundaryDeviationMm = 0.0;
    QStringList warnings;
};

class StraightConversionReport {
public:
    ReImportCheck writeAndVerify(
        const StraightSurfaceOutput& output,
        const QString& stepPath,
        const StepWriteSettings& settings,
        const TubeCAD::Tube::ToleranceProfile& tol) const;

    QJsonObject buildReport(
        const StraightSurfaceOutput& output,
        const ReImportCheck& check,
        const StepWriteSettings& settings,
        const TubeCAD::Tube::ToleranceProfile& tol) const;
};

} // namespace TubeCAD::Export
