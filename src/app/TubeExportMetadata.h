#pragma once

#include <core/tube/TubeReferenceTypes.h>
#include <QJsonObject>
#include <QByteArray>
#include <QString>

namespace TubeCAD::App {

QString sourceFingerprint(const QByteArray& sourceBytes);
QJsonObject makeExportMetadata(const QString& fingerprint,
                               int sessionRevision,
                               const TubeCAD::Tube::TubeDatum& datum);

} // namespace TubeCAD::App
