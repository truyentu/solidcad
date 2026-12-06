#include "TubeFeatureListPresentation.h"

#include <algorithm>
#include <limits>

namespace TubeCAD::Ui {
namespace {

QString nearestBendLabel(
    const TubeCAD::Import::MappedBoundaryFeature& feature,
    const std::vector<TubeCAD::Tube::ReferenceSegment>& segments)
{
    const double centerS = 0.5 * (feature.sMinMm + feature.sMaxMm);
    double bestDistance = std::numeric_limits<double>::max();
    int bendIndex = 0;
    int nearestIndex = 0;
    for (const auto& segment : segments) {
        if (segment.type != TubeCAD::Tube::ReferenceSegmentType::Arc) {
            continue;
        }
        ++bendIndex;
        double distance = 0.0;
        if (centerS < segment.sStartMm) {
            distance = segment.sStartMm - centerS;
        } else if (centerS > segment.sEndMm) {
            distance = centerS - segment.sEndMm;
        }
        if (distance < bestDistance) {
            bestDistance = distance;
            nearestIndex = bendIndex;
        }
    }
    return nearestIndex == 0 ? QStringLiteral("—")
                             : QStringLiteral("bend_%1").arg(nearestIndex);
}

int bendCountFromDatum(
    const TubeCAD::Import::MappedBoundaryFeature& feature,
    const std::vector<TubeCAD::Tube::ReferenceSegment>& segments)
{
    const double centerS = 0.5 * (feature.sMinMm + feature.sMaxMm);
    return static_cast<int>(std::count_if(
        segments.begin(), segments.end(),
        [centerS](const TubeCAD::Tube::ReferenceSegment& segment) {
            return segment.type == TubeCAD::Tube::ReferenceSegmentType::Arc &&
                   segment.sEndMm <= centerS;
        }));
}

bool isWarningStatus(const QString& status)
{
    return status == QStringLiteral("partial") ||
           status == QStringLiteral("unsupported") ||
           status == QStringLiteral("ambiguous");
}

} // namespace

TubeFeatureListRow makeFeatureListRow(
    const TubeCAD::Import::MappedBoundaryFeature& feature,
    const std::vector<TubeCAD::Tube::ReferenceSegment>& segments)
{
    TubeFeatureListRow row;
    row.id = feature.id;
    row.kind = QStringLiteral("OD boundary");
    row.status = feature.status;
    row.sRange = QStringLiteral("%1 .. %2")
        .arg(feature.sMinMm, 0, 'f', 3)
        .arg(feature.sMaxMm, 0, 'f', 3);
    row.thetaGlobal = QStringLiteral("%1 .. %2")
        .arg(feature.thetaMinRad, 0, 'f', 4)
        .arg(feature.thetaMaxRad, 0, 'f', 4);
    row.thetaLocal = row.thetaGlobal;
    row.nearestBend = nearestBendLabel(feature, segments);
    row.bendCountFromDatum = QString::number(bendCountFromDatum(feature, segments));
    row.warning = isWarningStatus(feature.status);
    row.warningTooltip = feature.warnings.join(QStringLiteral("\n"));
    return row;
}

} // namespace TubeCAD::Ui
