#include "YbcBaselineComparison.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

#include <cmath>

namespace TubeCAD::Tube {
namespace {

// Compare as integers at the serialized precision so a sign flip of C is
// always a mismatch and no angular tolerance can hide it.
long long quantize(double value, int decimals) {
    return std::llround(value * std::pow(10.0, decimals));
}

QJsonObject firstTube(const QJsonObject& doc) {
    return doc.value(QStringLiteral("tubes")).toArray().at(0).toObject();
}

} // namespace

YbcComparisonResult compareYbcToBaseline(const QJsonObject& actual,
                                         const std::optional<QJsonObject>& golden,
                                         int decimals) {
    YbcComparisonResult result;
    if (!golden) {
        result.status = YbcComparisonStatus::NotComparable;
        return result;
    }

    const QJsonObject actualTube = firstTube(actual);
    const QJsonObject goldenTube = firstTube(*golden);
    const QJsonArray actualRows = actualTube.value(QStringLiteral("YBC")).toArray();
    const QJsonArray goldenRows = goldenTube.value(QStringLiteral("YBC")).toArray();

    if (actualRows.size() != goldenRows.size()) {
        result.differences << QStringLiteral("row count: actual %1, golden %2")
                                  .arg(actualRows.size()).arg(goldenRows.size());
    }

    static const char* const kFields[] = {"Y", "B", "C", "Larc", "Radius"};
    const int rowCount = std::min(actualRows.size(), goldenRows.size());
    for (int i = 0; i < rowCount; ++i) {
        const QJsonObject a = actualRows.at(i).toObject();
        const QJsonObject g = goldenRows.at(i).toObject();
        for (const char* field : kFields) {
            const QString key = QString::fromLatin1(field);
            const double av = a.value(key).toDouble();
            const double gv = g.value(key).toDouble();
            if (quantize(av, decimals) != quantize(gv, decimals)) {
                result.differences << QStringLiteral("row %1 %2: actual %3, golden %4")
                                          .arg(i).arg(key)
                                          .arg(av, 0, 'f', decimals)
                                          .arg(gv, 0, 'f', decimals);
            }
        }
    }

    const double actualLsum = actualTube.value(QStringLiteral("Lsum")).toDouble();
    const double goldenLsum = goldenTube.value(QStringLiteral("Lsum")).toDouble();
    if (quantize(actualLsum, decimals) != quantize(goldenLsum, decimals)) {
        result.differences << QStringLiteral("Lsum: actual %1, golden %2")
                                  .arg(actualLsum, 0, 'f', decimals)
                                  .arg(goldenLsum, 0, 'f', decimals);
    }

    result.status = result.differences.isEmpty() ? YbcComparisonStatus::Match
                                                 : YbcComparisonStatus::Mismatch;
    return result;
}

std::optional<QJsonObject> loadGoldenYbc(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        return std::nullopt;
    }
    return doc.object();
}

} // namespace TubeCAD::Tube
