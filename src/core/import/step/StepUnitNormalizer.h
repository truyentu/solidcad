#pragma once

#include <QString>
#include <QStringList>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::Import {

struct StepLoadResult {
    TopoDS_Shape shape;
    QString detectedUnit;
    bool success = false;
    QString errorMessage;
    QStringList warnings;
};

class StepUnitNormalizer {
public:
    StepLoadResult load(const QString& path) const;
};

} // namespace TubeCAD::Import
