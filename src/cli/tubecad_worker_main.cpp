#include "WorkerResult.h"

#include <core/export/StraightNotchedTubeExporter.h>
#include <core/import/solidworks/SolidWorksTubePayloadConverter.h>
#include <core/import/solidworks/SolidWorksTubePayloadReader.h>
#include <core/occt/RollCageProject.h>

#ifdef TUBECAD_HAS_NEW_LIBS
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Workspace/SandboxRpcEngine.h>
#ifndef __EMSCRIPTEN__
#include <TubeCAD/Workspace/WebSocketRpcServer.h>
#endif
#endif

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <cstdio>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStringList>
#include <QTextStream>
#include <QTimer>

#include <Standard_Failure.hxx>

#include <cstdlib>
#include <exception>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef near
#undef near
#endif
#ifdef far
#undef far
#endif
#endif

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
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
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
        const QCommandLineOption helpOpt = parser.addHelpOption();
        const QCommandLineOption inputOpt(QStringList{QStringLiteral("input")},
                                          QStringLiteral("Payload input folder or .tctrace.jsonl path."),
                                          QStringLiteral("path"));
        const QCommandLineOption outputOpt(QStringList{QStringLiteral("output")},
                                           QStringLiteral("Output folder or file."),
                                           QStringLiteral("path"));
        const QCommandLineOption modeOpt(QStringList{QStringLiteral("mode")},
                                         QStringLiteral("Worker mode (solidworks-payload-straight | export-ai-schema | sandbox-rpc | web-ws | replay-trace)."),
                                         QStringLiteral("mode"),
                                         QStringLiteral("solidworks-payload-straight"));
        const QCommandLineOption projectOpt(QStringList{QStringLiteral("project"), QStringLiteral("baseline")},
                                            QStringLiteral("Optional initial .tcproj path for sandbox-rpc, web-ws or replay-trace."),
                                            QStringLiteral("file"));
        const QCommandLineOption shmScanOpt(QStringList{QStringLiteral("shm-scan")},
                                            QStringLiteral("Optional Read-Only Shared Memory name for ImmutableRawMesh + ScanBvh."),
                                            QStringLiteral("name"));
        const QCommandLineOption hostOpt(QStringList{QStringLiteral("host")},
                                         QStringLiteral("Bind host for --mode=web-ws (default: 127.0.0.1)."),
                                         QStringLiteral("host"),
                                         QStringLiteral("127.0.0.1"));
        const QCommandLineOption portOpt(QStringList{QStringLiteral("port")},
                                         QStringLiteral("Bind TCP port for --mode=web-ws (0 = ephemeral port)."),
                                         QStringLiteral("port"),
                                         QStringLiteral("0"));
        const QCommandLineOption tokenOpt(QStringList{QStringLiteral("token")},
                                          QStringLiteral("Explicit session token for --mode=web-ws."),
                                          QStringLiteral("secret"));
        const QCommandLineOption allowedOriginOpt(QStringList{QStringLiteral("allowed-origin")},
                                                  QStringLiteral("Additional allowed HTTP Origin(s) for --mode=web-ws."),
                                                  QStringLiteral("origin"));
        const QCommandLineOption workspaceRootOpt(QStringList{QStringLiteral("workspace-root")},
                                                  QStringLiteral("Optional sandboxed host directory root for --mode=web-ws."),
                                                  QStringLiteral("dir"));
        const QCommandLineOption allowLanOpt(QStringLiteral("allow-lan"),
                                             QStringLiteral("Allow non-loopback bind in --mode=web-ws (requires --token >= 16 chars)."));
        const QCommandLineOption allowUnauthLocalOpt(QStringLiteral("allow-unauthenticated-local"),
                                                     QStringLiteral("Disable session token requirement on loopback in --mode=web-ws."));
        const QCommandLineOption parentPidOpt(QStringLiteral("parent-pid"),
                                              QStringLiteral("Optional parent PID watchdog for --mode=web-ws (auto-exits if parent dies)."),
                                              QStringLiteral("pid"));
        const QCommandLineOption writeStepOpt(QStringLiteral("write-step"), QStringLiteral("Write straight STEP."));
        const QCommandLineOption writeReportOpt(QStringLiteral("write-report"), QStringLiteral("Write straight JSON report."));
        parser.addOption(inputOpt);
        parser.addOption(outputOpt);
        parser.addOption(modeOpt);
        parser.addOption(projectOpt);
        parser.addOption(shmScanOpt);
        parser.addOption(hostOpt);
        parser.addOption(portOpt);
        parser.addOption(tokenOpt);
        parser.addOption(allowedOriginOpt);
        parser.addOption(workspaceRootOpt);
        parser.addOption(allowLanOpt);
        parser.addOption(allowUnauthLocalOpt);
        parser.addOption(parentPidOpt);
        parser.addOption(writeStepOpt);
        parser.addOption(writeReportOpt);
        if (!parser.parse(app.arguments())) {
            QTextStream(stderr) << parser.errorText() << Qt::endl;
            return kExitBadArguments;
        }
        if (parser.isSet(helpOpt)) {
            QTextStream(stdout) << parser.helpText();
            return 0;
        }

        result.inputFolder = parser.value(inputOpt);
        result.outputFolder = parser.value(outputOpt);

        const QString mode = parser.value(modeOpt);
#ifdef TUBECAD_HAS_NEW_LIBS
        if (mode == QStringLiteral("export-ai-schema")) {
            const QJsonObject schemaObj = TubeCAD::Model::FeatureRegistry::instance().exportAiJsonSchema();
            const QByteArray payloadBytes = QJsonDocument(schemaObj).toJson(QJsonDocument::Indented);
            if (!result.outputFolder.isEmpty()) {
                QString outPath = result.outputFolder;
                if (!outPath.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)) {
                    QDir().mkpath(outPath);
                    outPath = QDir(outPath).filePath(QStringLiteral("ai_feature_schema.json"));
                } else {
                    QFileInfo(outPath).dir().mkpath(QStringLiteral("."));
                }
                QSaveFile outFile(outPath);
                if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
                    outFile.write(payloadBytes) != payloadBytes.size() ||
                    !outFile.commit()) {
                    QTextStream(stderr) << "Failed to write AI schema to: " << outPath << Qt::endl;
                    return kExitExportFailed;
                }
            } else {
                QTextStream(stdout) << QString::fromUtf8(payloadBytes);
            }
            return 0;
        }

        if (mode == QStringLiteral("sandbox-rpc")) {
            TubeCAD::Workspace::SandboxRpcServer rpcServer;
            const QString projPath = parser.value(projectOpt);
            if (!projPath.isEmpty()) {
                QString err;
                if (!rpcServer.loadWorkspaceFile(projPath, &err)) {
                    QTextStream(stderr) << "Failed to load --project: " << err << Qt::endl;
                    return kExitInvalidPayload;
                }
            }
            const QString shmName = parser.value(shmScanOpt);
            if (!shmName.isEmpty()) {
                QString err;
                if (!rpcServer.attachSharedScan(shmName, nullptr, &err)) {
                    QTextStream(stderr) << "Failed to attach --shm-scan: " << err << Qt::endl;
                    return kExitInvalidPayload;
                }
            }
            return rpcServer.runStdioLoop();
        }

#ifndef __EMSCRIPTEN__
        if (mode == QStringLiteral("web-ws")) {
            bool portOk = false;
            const int parsedPort = parser.value(portOpt).toInt(&portOk);
            if (!portOk || parsedPort < 0 || parsedPort > 65535) {
                QTextStream(stderr) << "Invalid --port value: " << parser.value(portOpt) << Qt::endl;
                return kExitBadArguments;
            }

            TubeCAD::Workspace::SandboxRpcServer rpcServer;
            const QString projPath = parser.value(projectOpt);
            if (!projPath.isEmpty()) {
                QString err;
                if (!rpcServer.loadWorkspaceFile(projPath, &err)) {
                    QTextStream(stderr) << "Failed to load --project: " << err << Qt::endl;
                    return kExitInvalidPayload;
                }
            }
            const QString shmName = parser.value(shmScanOpt);
            if (!shmName.isEmpty()) {
                QString err;
                if (!rpcServer.attachSharedScan(shmName, nullptr, &err)) {
                    QTextStream(stderr) << "Failed to attach --shm-scan: " << err << Qt::endl;
                    return kExitInvalidPayload;
                }
            }

            TubeCAD::Workspace::WebSocketServerOptions wsOpts;
            wsOpts.host = parser.value(hostOpt);
            wsOpts.port = static_cast<quint16>(parsedPort);
            wsOpts.sessionToken = parser.value(tokenOpt);
            wsOpts.allowedOrigins = parser.values(allowedOriginOpt);
            wsOpts.allowedWorkspaceRoot = parser.value(workspaceRootOpt);
            wsOpts.allowLan = parser.isSet(allowLanOpt);
            wsOpts.allowUnauthenticatedLocal = parser.isSet(allowUnauthLocalOpt);

            TubeCAD::Workspace::WebSocketRpcServer wsServer(&rpcServer);
            QString wsErr;
            if (!wsServer.start(wsOpts, &wsErr)) {
                QTextStream(stderr) << wsErr << Qt::endl;
                return kExitBadArguments;
            }

            QTimer parentWatchdog;
#ifdef _WIN32
            const qint64 parentPid = parser.value(parentPidOpt).toLongLong();
            if (parentPid > 0) {
                HANDLE hParent = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(parentPid));
                if (!hParent) {
                    return 0;
                }
                QObject::connect(&parentWatchdog, &QTimer::timeout, &app, [hParent]() {
                    if (WaitForSingleObject(hParent, 0) != WAIT_TIMEOUT) {
                        CloseHandle(hParent);
                        QCoreApplication::exit(0);
                    }
                });
                parentWatchdog.start(250);
            }
#endif

            const QJsonObject listenObj{
                {QStringLiteral("status"), QStringLiteral("listening")},
                {QStringLiteral("mode"), QStringLiteral("web-ws")},
                {QStringLiteral("host"), wsServer.listeningHost()},
                {QStringLiteral("port"), static_cast<int>(wsServer.listeningPort())},
                {QStringLiteral("token"), wsServer.sessionToken()},
                {QStringLiteral("wsUrl"), wsServer.wsUrl()}
            };
            QTextStream outStream(stdout);
            outStream << QString::fromUtf8(QJsonDocument(listenObj).toJson(QJsonDocument::Compact)) << Qt::endl;
            outStream.flush();
            std::fflush(stdout);
            return app.exec();
        }
#endif

        if (mode == QStringLiteral("replay-trace") || mode == QStringLiteral("eval-replay")) {
            if (result.inputFolder.isEmpty() || result.outputFolder.isEmpty()) {
                QTextStream(stderr) << "--input <.tctrace.jsonl> and --output <dir> are required for --mode=" << mode << Qt::endl;
                return kExitBadArguments;
            }
            const auto rep = TubeCAD::Workspace::TraceReplayRunner::replayTraceFile(
                result.inputFolder, result.outputFolder, parser.value(projectOpt));
            if (!rep.success) {
                QTextStream(stderr) << "Trace replay failed: " << rep.errorMessage << Qt::endl;
                return kExitConversionFailed;
            }
            return 0;
        }
#endif

        if (result.inputFolder.isEmpty() || result.outputFolder.isEmpty()) {
            result.errorMessage = QStringLiteral("--input and --output are required.");
            QTextStream(stderr) << result.errorMessage << Qt::endl;
            return kExitBadArguments;
        }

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
    } catch (const Standard_Failure& ex) {
        result.errorMessage = QStringLiteral("Unhandled OCCT exception: %1").arg(QLatin1String(ex.GetMessageString()));
        writeWorkerResult(result);
        writeWorkerLog(result, metadataPath, stepPath, timer.elapsed());
        return kExitUnhandledException;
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
