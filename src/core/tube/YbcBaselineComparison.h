#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <optional>

namespace TubeCAD::Tube {

enum class YbcComparisonStatus { Match, Mismatch, NotComparable };

struct YbcComparisonResult {
    YbcComparisonStatus status = YbcComparisonStatus::NotComparable;
    QStringList differences;
};

// Compares serialized YBC JSON (YbcCompatibilityExporter layout) at the
// baseline precision (2 decimals). Only tubes[0].YBC rows and Lsum are
// compared; metadata such as fingerprints, timestamps and paths is ignored.
// An absent golden is NotComparable, never Match.
YbcComparisonResult compareYbcToBaseline(const QJsonObject& actual,
                                         const std::optional<QJsonObject>& golden,
                                         int decimals = 2);

// Returns nullopt when the golden file does not exist or is not a JSON object.
std::optional<QJsonObject> loadGoldenYbc(const QString& path);

} // namespace TubeCAD::Tube
