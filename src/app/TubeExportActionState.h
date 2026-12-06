#pragma once

namespace TubeCAD::App {

struct ExportActionAvailability {
    bool straightSurface = false;
    bool ybc = false;
    bool report = false;
};

ExportActionAvailability exportActionAvailability(
    bool hasAnalysisResult,
    bool laserExportEligible,
    bool datumYbcExportable,
    bool ybcSuccess);

} // namespace TubeCAD::App
