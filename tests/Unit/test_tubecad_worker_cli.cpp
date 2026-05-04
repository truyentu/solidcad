#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include <iostream>

#include <cli/WorkerResult.h>

#define EXPECT_TRUE(e) do { if (!(e)) { std::cerr << "FAIL " #e " line " << __LINE__ << std::endl; return 1; } } while (0)
#define EXPECT_EQ(a,b) do { if (!((a)==(b))) { std::cerr << "FAIL EQ line " << __LINE__ << std::endl; return 1; } } while (0)

static int testWorkerResultSerializesCoreFields() {
    TubeCAD::Cli::WorkerResult result;
    result.success = true;
    result.inputFolder = QStringLiteral("E:/payload");
    result.outputFolder = QStringLiteral("E:/out");
    result.straightStepPath = QStringLiteral("E:/out/straight.step");
    result.straightReportPath = QStringLiteral("E:/out/straight.json");
    result.camSafeStep = true;
    result.camSafeFaceCount = 1;
    result.camSafeCylindricalSurfaceCount = 1;
    result.notchCount = 3;
    result.warnings << QStringLiteral("diagnostic");

    const QJsonObject json = TubeCAD::Cli::workerResultToJson(result);
    EXPECT_TRUE(json.value(QStringLiteral("success")).toBool());
    EXPECT_EQ(json.value(QStringLiteral("camSafeFaceCount")).toInt(), 1);
    EXPECT_EQ(json.value(QStringLiteral("notchCount")).toInt(), 3);
    EXPECT_EQ(json.value(QStringLiteral("warnings")).toArray().size(), 1);
    return 0;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    EXPECT_EQ(testWorkerResultSerializesCoreFields(), 0);
    return 0;
}
