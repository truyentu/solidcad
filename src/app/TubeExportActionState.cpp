#include "TubeExportActionState.h"

namespace TubeCAD::App {

ExportActionAvailability exportActionAvailability(
    bool hasAnalysisResult,
    bool laserExportEligible,
    bool datumYbcExportable,
    bool ybcSuccess)
{
    ExportActionAvailability state;
    state.straightSurface = hasAnalysisResult && laserExportEligible;
    state.ybc = hasAnalysisResult && datumYbcExportable && ybcSuccess;
    state.report = hasAnalysisResult;
    return state;
}

} // namespace TubeCAD::App
