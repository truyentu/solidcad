#include "WorkerResult.h"

#include <core/export/StraightNotchedTubeExporter.h>
#include <core/import/solidworks/SolidWorksTubePayloadConverter.h>
#include <core/import/solidworks/SolidWorksTubePayloadReader.h>
#include <core/occt/RollCageProject.h>

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QTextStream>

#include <exception>

namespace {

constexpr int kExitBadArguments = 1;
constexpr int kExitInvalidPayload = 2;
constexpr int kExitConversionFailed = 3;
constexpr int kExitExportFailed = 4;
constexpr int kExitUnhandledException = 5;

void appendUnique(QStringList& out, const QString& text) {
    if (!text.isEmpty() && !out.contains(text)) {
        out << text;
    }
}

void appendJsonStringArray(QStringList& out, const QJsonValue& value) {
    const QJsonArray array = value.toArray();
    for (const QJsonValue& item : array) {
        appendUnique(out, item.toString());
    }
}

void writeWorkerResult(const TubeCAD::Cli::WorkerResult& result) {
    if (result.outputFolder.isEmpty()) {
        return;
    }
    QDir().mkpath(result.outputFolder);
    QFile file(QDir(result.outputFolder).filePath(QStringLiteral("worker_result.json")));
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(TubeCAD::Cli::workerResultToJson(result)).toJson(QJsonDocument::Indented));
    }
}

void writeWorkerLog(const TubeCAD::Cli::WorkerResult& result,
                    const QString& metadataPath,
                    const QString& stepPath,
                    qint64 elapsedMs) {
    if (result.outputFolder.isEmpty()) {
        return;
    }
    QDir().mkpath(result.outputFolder);
    QFile file(QDir(result.outputFolder).filePath(QStringLiteral("worker.log")));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return;
    }

    QTextStream out(&file);
    out << "inputFolder=" << result.inputFolder << Qt::endl;
    out << "outputFolder=" << result.outputFolder << Qt::endl;
    out << "metadataPath=" << metadataPath << Qt::endl;
    out << "stepPath=" << stepPath << Qt::endl;
    out << "success=" << (result.success ? "true" : "false") << Qt::endl;
    out << "errorMessage=" << result.errorMessage << Qt::endl;
    out << "notchCount=" << result.notchCount << Qt::endl;
    out << "camSafeStep=" << (result.camSafeStep ? "true" : "false") << Qt::endl;
    out << "camSafeFaceCount=" << result.camSafeFaceCount << Qt::endl;
    out << "camSafeCylindricalSurfaceCount=" << result.camSafeCylindricalSurfaceCount << Qt::endl;
    out << "elapsedMs=" << elapsedMs << Qt::endl;
    for (const QString& warning : result.warnings) {
        out << "warning=" << warning << Qt::endl;
    }
}

bool loadStraightReport(TubeCAD::Cli::WorkerResult& result) {
    QFile file(result.straightReportPath);
    if (!file.open(QIODevice::ReadOnly)) {
        result.warnings << QStringLiteral("Cannot read straight report: %1").arg(result.straightReportPath);
        return false;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        result.warnings << QStringLiteral("Straight report is not a JSON object: %1").arg(result.straightReportPath);
        return false;
    }

    const QJsonObject json = doc.object();
    result.camSafeStep = json.value(QStringLiteral("camSafeStep")).toBool(false);
    result.camSafeFaceCount = json.value(QStringLiteral("camSafeFaceCount")).toInt(0);
    result.camSafeCylindricalSurfaceCount = json.value(QStringLiteral("camSafeCylindricalSurfaceCount")).toInt(0);
    result.notchCount = json.value(QStringLiteral("notches")).toArray().size();
    appendJsonStringArray(result.warnings, json.value(QStringLiteral("warnings")));
    appendJsonStringArray(result.warnings, json.value(QStringLiteral("camSafeWarnings")));
    return true;
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("tubecad_worker"));

    QElapsedTimer timer;
    timer.start();

    TubeCAD::Cli::WorkerResult result;
    QString metadataPath;
    QString stepPath;

    try {
        QCommandLineParser parser;
        parser.setApplicationDescription(QStringLiteral("TubeCAD headless worker"));
        parser.addHelpOption();
        const QCommandLineOption inputOpt(QStringList{QStringLiteral("input")},
                                          QStringLiteral("Payload input folder."),
                                          QStringLiteral("folder"));
        const QCommandLineOption outputOpt(QStringList{QStringLiteral("output")},
                                           QStringLiteral("Output folder."),
                                           QStringLiteral("folder"));
        const QCommandLineOption modeOpt(QStringList{QStringLiteral("mode")},
                                         QStringLiteral("Worker mode."),
                                         QStringLiteral("mode"),
                                         QStringLiteral("solidworks-payload-straight"));
        const QCommandLineOption writeStepOpt(QStringLiteral("write-step"), QStringLiteral("Write straight STEP."));
        const QCommandLineOption writeReportOpt(QStringLiteral("write-report"), QStringLiteral("Write straight JSON report."));
        parser.addOption(inputOpt);
        parser.addOption(outputOpt);
        parser.addOption(modeOpt);
        parser.addOption(writeStepOpt);
        parser.addOption(writeReportOpt);
        parser.process(app);

        result.inputFolder = parser.value(inputOpt);
        result.outputFolder = parser.value(outputOpt);

        if (result.inputFolder.isEmpty() || result.outputFolder.isEmpty()) {
            result.errorMessage = QStringLiteral("--input and --output are required.");
            QTextStream(stderr) << result.errorMessage << Qt::endl;
            return kExitBadArguments;
        }

        const QString mode = parser.value(modeOpt);
        if (mode != QStringLiteral("solidworks-payload-straight")) {
            result.errorMessage = QStringLiteral("Unsupported mode: %1").arg(mode);
            writeWorkerResult(result);
            writeWorkerLog(result, metadataPath, stepPath, timer.elapsed());
            return kExitBadArguments;
        }

        QDir().mkpath(result.outputFolder);
        const QDir inputDir(result.inputFolder);
        metadataPath = inputDir.filePath(QStringLiteral("tube_metadata.json"));
        stepPath = inputDir.filePath(QStringLiteral("tube_trimmed.step"));

        if (!QFileInfo::exists(metadataPath)) {
            result.errorMessage = QStringLiteral("Missing tube_metadata.json.");
            writeWorkerResult(result);
            writeWorkerLog(result, metadataPath, stepPath, timer.elapsed());
            return kExitInvalidPayload;
        }
        if (!QFileInfo::exists(stepPath)) {
            result.errorMessage = QStringLiteral("Missing tube_trimmed.step.");
            writeWorkerResult(result);
            writeWorkerLog(result, metadataPath, stepPath, timer.elapsed());
            return kExitInvalidPayload;
        }

        using namespace TubeCAD::Import::SolidWorks;
        SolidWorksTubePayloadReader reader;
        QString error;
        auto payload = reader.readFolder(result.inputFolder, error);
        if (!payload) {
            result.errorMessage = error;
            writeWorkerResult(result);
            writeWorkerLog(result, metadataPath, stepPath, timer.elapsed());
            return kExitInvalidPayload;
        }

        TopoDS_Shape sourceShape = reader.importStepShape(payload->stepPath, error);
        if (sourceShape.IsNull()) {
            result.errorMessage = error;
            writeWorkerResult(result);
            writeWorkerLog(result, metadataPath, stepPath, timer.elapsed());
            return kExitInvalidPayload;
        }

        SolidWorksTubePayloadConverter converter;
        auto tube = converter.toTubeMember(*payload, sourceShape, error);
        if (!tube) {
            result.errorMessage = error;
            writeWorkerResult(result);
            writeWorkerLog(result, metadataPath, stepPath, timer.elapsed());
            return kExitConversionFailed;
        }

        RollCageProject project;
        const int tubeId = project.addTube(*tube);

        const QString straightBase = QDir(result.outputFolder).filePath(QStringLiteral("straight"));
        result.straightStepPath = straightBase + QStringLiteral(".step");
        result.straightReportPath = straightBase + QStringLiteral(".json");

        TubeCAD::Export::StraightExportOptions options;
        options.writeStep = parser.isSet(writeStepOpt);
        options.writeReport = parser.isSet(writeReportOpt);
        options.writeStl = false;
        options.includeStepAnnotations = true;
        options.extractNotches = !tube->explicitNotchLoops.empty();
        options.notchReconstructionMode = TubeCAD::Export::StraightNotchReconstructionMode::OuterSurfaceLaserPath;
        options.previewGeometryMode = TubeCAD::Export::StraightPreviewGeometryMode::AnalyticTrimmedCylinder;

        TubeCAD::Export::StraightNotchedTubeExporter exporter;
        const TubeCAD::Export::StraightExportResult exportResult =
            exporter.exportTube(project, tubeId, straightBase, options);
        for (const QString& warning : exportResult.warnings) {
            appendUnique(result.warnings, warning);
        }
        if (!exportResult.success) {
            result.errorMessage = exportResult.errorMessage.isEmpty()
                ? QStringLiteral("Straight export failed.")
                : exportResult.errorMessage;
            writeWorkerResult(result);
            writeWorkerLog(result, metadataPath, stepPath, timer.elapsed());
            return kExitExportFailed;
        }

        if (options.writeReport) {
            loadStraightReport(result);
        } else {
            result.notchCount = static_cast<int>(payload->notches.size());
        }

        result.success = true;
        writeWorkerResult(result);
        writeWorkerLog(result, metadataPath, stepPath, timer.elapsed());
        return 0;
    } catch (const std::exception& ex) {
        result.errorMessage = QStringLiteral("Unhandled exception: %1").arg(QString::fromLocal8Bit(ex.what()));
        writeWorkerResult(result);
        writeWorkerLog(result, metadataPath, stepPath, timer.elapsed());
        return kExitUnhandledException;
    } catch (...) {
        result.errorMessage = QStringLiteral("Unhandled unknown exception.");
        writeWorkerResult(result);
        writeWorkerLog(result, metadataPath, stepPath, timer.elapsed());
        return kExitUnhandledException;
    }
}
