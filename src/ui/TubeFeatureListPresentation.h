#pragma once

#include <core/import/step/OdBoundaryMapper.h>
#include <core/tube/TubeReferenceTypes.h>

#include <QString>
#include <vector>

namespace TubeCAD::Ui {

struct TubeFeatureListRow {
    QString id;
    QString kind;
    QString status;
    QString sRange;
    QString thetaGlobal;
    QString thetaLocal;
    QString nearestBend;
    QString bendCountFromDatum;
    bool warning = false;
    QString warningTooltip;
};

TubeFeatureListRow makeFeatureListRow(
    const TubeCAD::Import::MappedBoundaryFeature& feature,
    const std::vector<TubeCAD::Tube::ReferenceSegment>& segments);

} // namespace TubeCAD::Ui
