#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace TubeCAD::Cli {

struct WorkerResult {
    bool success = false;
    QString errorMessage;
    QString inputFolder;
    QString outputFolder;
    QString straightStepPath;
    QString straightReportPath;
    bool camSafeStep = false;
    int camSafeFaceCount = 0;
    int camSafeCylindricalSurfaceCount = 0;
    int notchCount = 0;
    QStringList warnings;
};

inline QJsonArray stringListToJson(const QStringList& values) {
    QJsonArray array;
    for (const QString& value : values) {
        array.append(value);
    }
    return array;
}

inline QJsonObject workerResultToJson(const WorkerResult& result) {
    QJsonObject json;
    json.insert(QStringLiteral("success"), result.success);
    json.insert(QStringLiteral("errorMessage"), result.errorMessage);
    json.insert(QStringLiteral("inputFolder"), result.inputFolder);
    json.insert(QStringLiteral("outputFolder"), result.outputFolder);
    json.insert(QStringLiteral("straightStepPath"), result.straightStepPath);
    json.insert(QStringLiteral("straightReportPath"), result.straightReportPath);
    json.insert(QStringLiteral("camSafeStep"), result.camSafeStep);
    json.insert(QStringLiteral("camSafeFaceCount"), result.camSafeFaceCount);
    json.insert(QStringLiteral("camSafeCylindricalSurfaceCount"), result.camSafeCylindricalSurfaceCount);
    json.insert(QStringLiteral("notchCount"), result.notchCount);
    json.insert(QStringLiteral("warnings"), stringListToJson(result.warnings));
    return json;
}

} // namespace TubeCAD::Cli
