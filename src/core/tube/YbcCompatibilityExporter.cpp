#include "YbcCompatibilityExporter.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

#include <cmath>

namespace TubeCAD::Tube {
namespace {

double roundForExport(double value, int decimals) {
    const double scale = std::pow(10.0, decimals);
    return std::round(value * scale) / scale;
}

} // namespace

YbcExportResult YbcCompatibilityExporter::buildJson(
    const YbcResult& ybc,
    const YbcExportOptions& options) const {
    YbcExportResult result;
    if (!ybc.success) {
        result.errorMessage = QStringLiteral("Cannot export unsuccessful YBC result: %1")
            .arg(ybc.errorMessage);
        return result;
    }
    if (ybc.rows.empty()) {
        result.errorMessage = QStringLiteral("Cannot export YBC result without rows.");
        return result;
    }
    if (options.decimals < 0 || options.decimals > 9) {
        result.errorMessage = QStringLiteral("YBC decimal count must be in [0, 9].");
        return result;
    }

    QJsonArray rows;
    for (const YbcRowExact& exact : ybc.rows) {
        const double y = roundForExport(exact.yMm, options.decimals);
        const double b = roundForExport(exact.bDeg, options.decimals);
        const double c = roundForExport(exact.cDeg, options.decimals);
        const double larc = roundForExport(exact.larcMm, options.decimals);
        const double radius = roundForExport(exact.radiusMm, options.decimals);

        QJsonObject row;
        row.insert(QStringLiteral("Y"), y);
        row.insert(QStringLiteral("B"), b);
        row.insert(QStringLiteral("C"), c);
        row.insert(QStringLiteral("Larc"), larc);
        row.insert(QStringLiteral("Radius"), radius);
        rows.append(row);
        result.lsumMm += y + larc;
    }
    result.lsumMm = roundForExport(result.lsumMm, options.decimals);

    QJsonObject tube;
    tube.insert(QStringLiteral("name"), options.tubeName);
    if (options.diameterMm > 0.0) {
        tube.insert(QStringLiteral("Diameter"),
                    roundForExport(options.diameterMm, options.decimals));
    } else {
        tube.insert(QStringLiteral("Diameter"), QJsonValue::Null);
    }
    tube.insert(QStringLiteral("Lsum"), result.lsumMm);
    tube.insert(QStringLiteral("YBC"), rows);

    QJsonArray tubes;
    tubes.append(tube);
    result.json.insert(QStringLiteral("tube_count"), 1);
    result.json.insert(QStringLiteral("tubes"), tubes);
    result.success = true;
    return result;
}

bool YbcCompatibilityExporter::writeJson(
    const YbcExportResult& built,
    const QString& path,
    QString& errorMessage) const {
    errorMessage.clear();
    if (!built.success) {
        errorMessage = QStringLiteral("Cannot write unsuccessful YBC export: %1")
            .arg(built.errorMessage);
        return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        errorMessage = QStringLiteral("Failed to open YBC JSON output: %1").arg(path);
        return false;
    }
    const QByteArray payload = QJsonDocument(built.json).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size()) {
        errorMessage = QStringLiteral("Failed to write complete YBC JSON output: %1")
            .arg(path);
        return false;
    }
    return true;
}

} // namespace TubeCAD::Tube
