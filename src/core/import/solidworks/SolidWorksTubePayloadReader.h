#pragma once

#include "SolidWorksTubePayload.h"

#include <QByteArray>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <optional>

namespace TubeCAD::Import::SolidWorks {

class SolidWorksTubePayloadReader {
public:
    std::optional<SolidWorksTubePayload> readFolder(const QString& folderPath, QString& errorMessage) const;
    TopoDS_Shape importStepShape(const QString& stepPath, QString& errorMessage) const;

private:
    std::optional<SolidWorksTubePayload> readJson(const QString& folderPath,
                                                  const QByteArray& jsonBytes,
                                                  QString& errorMessage) const;
};

} // namespace TubeCAD::Import::SolidWorks
