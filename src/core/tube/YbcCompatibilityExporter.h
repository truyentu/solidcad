#pragma once

#include "YbcCalculator.h"

#include <QJsonObject>

namespace TubeCAD::Tube {

struct YbcExportOptions {
    QString tubeName = QStringLiteral("Tube_0");
    double diameterMm = 0.0;
    int decimals = 2;
};

struct YbcExportResult {
    QJsonObject json;
    double lsumMm = 0.0;
    bool success = false;
    QString errorMessage;
};

class YbcCompatibilityExporter {
public:
    YbcExportResult buildJson(const YbcResult& ybc,
                              const YbcExportOptions& options = {}) const;
    bool writeJson(const YbcExportResult& built,
                   const QString& path,
                   QString& errorMessage) const;
};

} // namespace TubeCAD::Tube
