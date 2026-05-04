#pragma once

#include "StraightExportTypes.h"

#include <core/occt/RollCageProject.h>

namespace TubeCAD::Export {

class DevelopedCenterline;

bool isEndTouchingLegacyBoundaryHint(const NotchLoop& loop,
                                     const DevelopedCenterline& centerline);

class StraightNotchedTubeExporter {
public:
    StraightExportResult exportTube(
        const RollCageProject& project,
        int tubeId,
        const QString& outputBasePath,
        const StraightExportOptions& options) const;

    StraightExportResult exportAll(
        const RollCageProject& project,
        const QString& outputFolder,
        const StraightExportOptions& options) const;
};

} // namespace TubeCAD::Export
