#include "StraightSurfaceGate.h"

namespace TubeCAD::Export {

void StraightSurfaceGate::apply(StraightSurfaceOutput& output,
                                const GateInput& input) const {
    QStringList blockers;
    if (output.shape.IsNull()) blockers << QStringLiteral("output shape is null");
    if (!output.valid) blockers << QStringLiteral("B-Rep is not valid");
    if (!output.analytic) blockers << QStringLiteral("surface is not analytic");
    if (!(output.radiusMm > 0.0)) blockers << QStringLiteral("OD radius is not positive");
    if (!(output.laserEnvelopeLengthMm > 0.0)) {
        blockers << QStringLiteral("laser envelope length is not positive");
    }

    const int tallied = output.mappedFeatureCount + output.partialFeatureCount +
                        output.unsupportedFeatureCount + output.ambiguousFeatureCount;
    if (tallied != output.sourceFeatureCount) {
        blockers << QStringLiteral("feature tally %1 does not match source count %2")
                        .arg(tallied).arg(output.sourceFeatureCount);
    }
    if (output.partialFeatureCount > 0) {
        blockers << QStringLiteral("%1 partial feature(s)").arg(output.partialFeatureCount);
    }
    if (output.unsupportedFeatureCount > 0) {
        blockers << QStringLiteral("%1 unsupported feature(s)")
                        .arg(output.unsupportedFeatureCount);
    }
    if (output.ambiguousFeatureCount > 0) {
        blockers << QStringLiteral("%1 ambiguous feature(s)")
                        .arg(output.ambiguousFeatureCount);
    }
    if (output.unresolvedBoundaryIntervalCount > 0) {
        blockers << QStringLiteral("%1 unresolved boundary interval(s)")
                        .arg(output.unresolvedBoundaryIntervalCount);
    }
    if (input.unresolvedEdgeCount > 0) {
        blockers << QStringLiteral("%1 unclassified OD edge(s)")
                        .arg(input.unresolvedEdgeCount);
    }
    if (input.boundariesAmbiguous) {
        blockers << QStringLiteral("boundary grouping is ambiguous");
    }

    output.complete = blockers.isEmpty();
    if (!input.datumConfirmedByUser) {
        blockers << QStringLiteral("datum not confirmed by user");
    }
    output.laserExportEligible = blockers.isEmpty();
    if (!output.laserExportEligible) {
        output.warnings << QStringLiteral("laserExportEligible=false: %1")
                               .arg(blockers.join(QStringLiteral("; ")));
    }
}

} // namespace TubeCAD::Export
