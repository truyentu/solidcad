#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <TopoDS_Shape.hxx>

namespace TubeCAD::Import {

struct StepImportReport {
    bool success = false;
    QString errorMessage;
    QString stepPath;
    int rootCount = 0;
    int transferredRootCount = 0;
    int solidCount = 0;
    int shellCount = 0;
    int faceCount = 0;
    int edgeCount = 0;
    int cylindricalFaceCount = 0;
    int toroidalFaceCount = 0;
    int planeFaceCount = 0;
    int bsplineFaceCount = 0;
    bool shapeValid = false;
    QStringList warnings;
    QJsonObject toJson() const;
};

struct StepImportResult {
    TopoDS_Shape shape;
    StepImportReport report;
};

class StepBRepImporter {
public:
    StepImportResult importFile(const QString& stepPath) const;
};

} // namespace TubeCAD::Import
