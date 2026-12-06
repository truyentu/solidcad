#include <core/tube/YbcCompatibilityExporter.h>

#include <QJsonArray>
#include <QJsonObject>

#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

using namespace TubeCAD::Tube;

static YbcResult threeRowsOf100004() {
    YbcResult result;
    result.success = true;
    for (int index = 0; index < 3; ++index) {
        YbcRowExact row;
        row.yMm = 100.004;
        row.bDeg = 45.0;
        row.cDeg = 0.0;
        row.larcMm = 0.0;
        row.radiusMm = 100.0;
        result.rows.push_back(row);
    }
    return result;
}

static int testLsumAccumulatesRoundedValues() {
    const YbcExportResult result =
        YbcCompatibilityExporter().buildJson(threeRowsOf100004());
    EXPECT_TRUE(result.success);
    EXPECT_NEAR(result.lsumMm, 300.00, 1.0e-9);
    return 0;
}

static int testStructureMatchesConsoleBaseline() {
    YbcExportOptions options;
    options.tubeName = QStringLiteral("Tube_0");
    options.diameterMm = 25.0;
    const YbcExportResult result =
        YbcCompatibilityExporter().buildJson(threeRowsOf100004(), options);
    EXPECT_TRUE(result.success);
    EXPECT_TRUE(result.json.value(QStringLiteral("tube_count")).toInt() == 1);

    const QJsonArray tubes = result.json.value(QStringLiteral("tubes")).toArray();
    EXPECT_TRUE(tubes.size() == 1);
    const QJsonObject tube = tubes.at(0).toObject();
    EXPECT_TRUE(tube.value(QStringLiteral("name")).toString() == QStringLiteral("Tube_0"));
    EXPECT_NEAR(tube.value(QStringLiteral("Diameter")).toDouble(), 25.0, 1.0e-9);
    EXPECT_NEAR(tube.value(QStringLiteral("Lsum")).toDouble(), 300.00, 1.0e-9);

    const QJsonArray rows = tube.value(QStringLiteral("YBC")).toArray();
    EXPECT_TRUE(rows.size() == 3);
    const QJsonObject row0 = rows.at(0).toObject();
    EXPECT_TRUE(row0.size() == 5);
    for (const char* key : {"Y", "B", "C", "Larc", "Radius"}) {
        EXPECT_TRUE(row0.contains(QString::fromLatin1(key)));
    }
    EXPECT_NEAR(row0.value(QStringLiteral("Y")).toDouble(), 100.00, 1.0e-9);
    return 0;
}

static int testNonPositiveDiameterWritesNull() {
    YbcExportOptions options;
    options.diameterMm = 0.0;
    const YbcExportResult result =
        YbcCompatibilityExporter().buildJson(threeRowsOf100004(), options);
    EXPECT_TRUE(result.success);
    const QJsonObject tube = result.json.value(QStringLiteral("tubes"))
        .toArray().at(0).toObject();
    EXPECT_TRUE(tube.value(QStringLiteral("Diameter")).isNull());
    return 0;
}

static int testFailedYbcIsNotExported() {
    YbcResult failed;
    failed.success = false;
    failed.errorMessage = QStringLiteral("no bend");
    const YbcExportResult result = YbcCompatibilityExporter().buildJson(failed);
    EXPECT_TRUE(!result.success);
    EXPECT_TRUE(!result.errorMessage.isEmpty());
    return 0;
}

int main() {
    if (int result = testLsumAccumulatesRoundedValues()) return result;
    if (int result = testStructureMatchesConsoleBaseline()) return result;
    if (int result = testNonPositiveDiameterWritesNull()) return result;
    if (int result = testFailedYbcIsNotExported()) return result;
    std::cout << "test_ybc_compatibility_exporter OK" << std::endl;
    return 0;
}
