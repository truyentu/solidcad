// libs/TubeCAD.Workspace/src/TraceReplayRunner.cpp
// Layer 2 Deterministic FlightRecorder (.tctrace.jsonl) Replay & Multimodal Sensor Enrichment (AD-03/AD-05, ZERO VTK/QtGui).
#include <TubeCAD/Workspace/SandboxRpcEngine.h>

#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/CadContextSnapshot.h>
#include <TubeCAD/Workspace/CpuOrthoIdShader.h>
#include <TubeCAD/Workspace/HlrSvgExporter.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>

namespace TubeCAD::Workspace {

namespace {

bool writeJsonAtomic(const QString& path, const QJsonObject& obj)
{
    QFileInfo(path).dir().mkpath(QStringLiteral("."));
    const QByteArray bytes = QJsonDocument(obj).toJson(QJsonDocument::Indented);
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
           f.write(bytes) == bytes.size() &&
           f.commit();
}

} // namespace

QJsonObject TraceReplayReport::toJson() const
{
    QJsonArray pngs, svgs, jsons;
    for (const QString& p : orthoPngPaths) pngs.append(p);
    for (const QString& p : hlrSvgPaths) svgs.append(p);
    for (const QString& p : brepJsonPaths) jsons.append(p);

    return QJsonObject{
        {QStringLiteral("success"), success},
        {QStringLiteral("errorMessage"), errorMessage},
        {QStringLiteral("totalRecords"), totalRecords},
        {QStringLiteral("replayedCommits"), replayedCommits},
        {QStringLiteral("replayedUndos"), replayedUndos},
        {QStringLiteral("replayedRedos"), replayedRedos},
        {QStringLiteral("dpoPairsObserved"), dpoPairsObserved},
        {QStringLiteral("shopVerifiedMilestones"), shopVerifiedMilestones},
        {QStringLiteral("hashMatches"), hashMatches},
        {QStringLiteral("hashMismatches"), hashMismatches},
        {QStringLiteral("finalVolumeMm3"), finalVolumeMm3},
        {QStringLiteral("finalRewardTotal"), finalRewardTotal},
        {QStringLiteral("orthoPngPaths"), pngs},
        {QStringLiteral("hlrSvgPaths"), svgs},
        {QStringLiteral("brepJsonPaths"), jsons}
    };
}

TraceReplayReport TraceReplayRunner::replayTraceFile(
    const QString& traceJsonlPath,
    const QString& outputDir,
    const QString& baselineProjectPath)
{
    TraceReplayReport rep;
    if (traceJsonlPath.trimmed().isEmpty() || !QFileInfo::exists(traceJsonlPath)) {
        rep.errorMessage = QStringLiteral("Trace file does not exist: '%1'.").arg(traceJsonlPath);
        return rep;
    }
    if (outputDir.trimmed().isEmpty()) {
        rep.errorMessage = QStringLiteral("Output directory is required for --mode=replay-trace.");
        return rep;
    }
    QDir().mkpath(outputDir);

    CadWorkspaceDocument ws;
    if (!baselineProjectPath.trimmed().isEmpty()) {
        QString loadErr;
        if (!ws.loadFromFile(baselineProjectPath, &loadErr)) {
            rep.errorMessage = QStringLiteral("Failed to load baseline project '%1': %2")
                .arg(baselineProjectPath, loadErr);
            writeJsonAtomic(QDir(outputDir).filePath(QStringLiteral("replay_report.json")), rep.toJson());
            return rep;
        }
    }

    QFile inFile(traceJsonlPath);
    if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        rep.errorMessage = QStringLiteral("Cannot open trace file '%1'.").arg(traceJsonlPath);
        writeJsonAtomic(QDir(outputDir).filePath(QStringLiteral("replay_report.json")), rep.toJson());
        return rep;
    }

    std::vector<Model::ExecutedCadTransaction> undoStack;
    std::vector<Model::ExecutedCadTransaction> redoStack;
    int stepIdx = 0;

    auto verifyExpectedDocHash = [&](const QString& expectedHash, bool allowPartOnlyFallback) {
        if (expectedHash.isEmpty()) return;
        const auto ctx = ws.makeContext();
        const QString docOnly = Model::CadTransactionExecutor::computeDocumentStateHash(ws.partDocument());
        const QString combined = docOnly + (ctx.domainExecutor ? ctx.domainExecutor->computeExtraDomainHash() : QString());
        const QString wsHash = ws.computeWorkspaceStateHash();
        const bool ok = (combined == expectedHash) || (wsHash == expectedHash) ||
                        (allowPartOnlyFallback && docOnly == expectedHash);
        if (ok) ++rep.hashMatches;
        else ++rep.hashMismatches;
    };

    auto exportStepSensors = [&](const QString& tag) {
        const QString pngPath = QDir(outputDir).filePath(QStringLiteral("%1_ortho_2x2.png").arg(tag));
        const QString svgPath = QDir(outputDir).filePath(QStringLiteral("%1_hlr.svg").arg(tag));
        const QString jsonPath = QDir(outputDir).filePath(QStringLiteral("%1_brepnet.json").arg(tag));

        SnapshotCaptureOptions copts;
        copts.detailLevel = SnapshotDetailLevel::Full;
        copts.orthoQuadSheetPngPath = pngPath;
        copts.hlrHiddenLineSvgPath = svgPath;
        const auto snap = CadContextSnapshotBuilder::capture(ws, copts);
        if (writeJsonAtomic(jsonPath, snap.toJson())) rep.brepJsonPaths.append(jsonPath);
        if (QFileInfo::exists(pngPath)) rep.orthoPngPaths.append(pngPath);
        if (QFileInfo::exists(svgPath)) rep.hlrSvgPaths.append(svgPath);
    };

    while (!inFile.atEnd()) {
        const QByteArray rawLine = inFile.readLine().trimmed();
        if (rawLine.isEmpty()) continue;

        QJsonParseError perr;
        const QJsonDocument jdoc = QJsonDocument::fromJson(rawLine, &perr);
        if (perr.error != QJsonParseError::NoError || !jdoc.isObject()) {
            rep.errorMessage = QStringLiteral("Corrupt JSONL record at line %1: %2")
                .arg(rep.totalRecords + 1).arg(perr.errorString());
            writeJsonAtomic(QDir(outputDir).filePath(QStringLiteral("replay_report.json")), rep.toJson());
            return rep;
        }
        ++rep.totalRecords;
        const QJsonObject obj = jdoc.object();
        const QString kind = obj.value(QStringLiteral("kind")).toString();

        if (kind == QLatin1String("workspace_init")) {
            QString initErr;
            if (!ws.deserializeFromJson(obj.value(QStringLiteral("workspaceProject")).toObject(), QString(), &initErr)) {
                rep.errorMessage = QStringLiteral("Failed workspace_init deserialize: %1").arg(initErr);
                writeJsonAtomic(QDir(outputDir).filePath(QStringLiteral("replay_report.json")), rep.toJson());
                return rep;
            }
            const QString stlPath = obj.value(QStringLiteral("stlFilePath")).toString(ws.scanRef().filePath);
            if (!stlPath.isEmpty() && QFileInfo::exists(stlPath) &&
                (obj.value(QStringLiteral("autoLoadScan")).toBool(false) || QFileInfo(stlPath).size() <= 10 * 1024 * 1024)) {
                if (auto mesh = Scan::ImmutableRawMesh::loadFromFile(stlPath.toStdString()); mesh) {
                    if (auto bvh = Scan::ScanBvh::build(mesh); bvh) {
                        ws.setRawScanResources(std::move(mesh), std::move(bvh));
                    }
                }
            }
            undoStack.clear();
            redoStack.clear();
            verifyExpectedDocHash(obj.value(QStringLiteral("stateHash")).toString(), true);
        } else if (kind == QLatin1String("tx_commit")) {
            verifyExpectedDocHash(obj.value(QStringLiteral("stateHashBefore")).toString(), false);
            Model::CadTransaction tx;
            QString txErr;
            if (!Model::CadTransaction::fromJson(obj.value(QStringLiteral("transaction")).toObject(), tx, &txErr)) {
                rep.errorMessage = QStringLiteral("Invalid transaction in tx_commit: %1").arg(txErr);
                writeJsonAtomic(QDir(outputDir).filePath(QStringLiteral("replay_report.json")), rep.toJson());
                return rep;
            }
            Model::ExecutedCadTransaction exec;
            if (!ws.executeTransaction(tx, &exec, &txErr)) {
                rep.errorMessage = QStringLiteral("Replay tx_commit failed ('%1'): %2").arg(tx.txId, txErr);
                writeJsonAtomic(QDir(outputDir).filePath(QStringLiteral("replay_report.json")), rep.toJson());
                return rep;
            }
            undoStack.push_back(std::move(exec));
            redoStack.clear();
            ++rep.replayedCommits;
            ++stepIdx;
            verifyExpectedDocHash(obj.value(QStringLiteral("stateHashAfter")).toString(), false);
            exportStepSensors(QStringLiteral("step_%1").arg(stepIdx, 4, 10, QLatin1Char('0')));
        } else if (kind == QLatin1String("tx_undo")) {
            if (undoStack.empty()) {
                rep.errorMessage = QStringLiteral("Replay tx_undo encountered with empty undo stack.");
                writeJsonAtomic(QDir(outputDir).filePath(QStringLiteral("replay_report.json")), rep.toJson());
                return rep;
            }
            auto exec = std::move(undoStack.back());
            undoStack.pop_back();
            QString uErr;
            if (!ws.undoExecutedTransaction(exec, &uErr)) {
                rep.errorMessage = QStringLiteral("Replay tx_undo failed: %1").arg(uErr);
                writeJsonAtomic(QDir(outputDir).filePath(QStringLiteral("replay_report.json")), rep.toJson());
                return rep;
            }
            redoStack.push_back(std::move(exec));
            ++rep.replayedUndos;
            verifyExpectedDocHash(obj.value(QStringLiteral("stateHashRestored")).toString(), false);
        } else if (kind == QLatin1String("tx_redo")) {
            if (redoStack.empty()) {
                rep.errorMessage = QStringLiteral("Replay tx_redo encountered with empty redo stack.");
                writeJsonAtomic(QDir(outputDir).filePath(QStringLiteral("replay_report.json")), rep.toJson());
                return rep;
            }
            auto exec = std::move(redoStack.back());
            redoStack.pop_back();
            QString rErr;
            if (!ws.redoExecutedTransaction(exec, &rErr)) {
                rep.errorMessage = QStringLiteral("Replay tx_redo failed: %1").arg(rErr);
                writeJsonAtomic(QDir(outputDir).filePath(QStringLiteral("replay_report.json")), rep.toJson());
                return rep;
            }
            undoStack.push_back(std::move(exec));
            ++rep.replayedRedos;
            verifyExpectedDocHash(obj.value(QStringLiteral("stateHashAfter")).toString(), false);
        } else if (kind == QLatin1String("dpo_pair")) {
            ++rep.dpoPairsObserved;
        } else if (kind == QLatin1String("GOLD_SHOP_VERIFIED")) {
            ++rep.shopVerifiedMilestones;
            verifyExpectedDocHash(obj.value(QStringLiteral("stateHash")).toString(), true);
        }
    }

    if (rep.orthoPngPaths.isEmpty()) {
        exportStepSensors(QStringLiteral("final"));
    }

    const auto finalVerify = VerifierLoop::evaluateWorkspace(ws);
    rep.finalVolumeMm3 = finalVerify.totalVolumeMm3;
    rep.finalRewardTotal = finalVerify.rewardTotal;
    rep.success = (rep.hashMismatches == 0);
    if (!rep.success) {
        rep.errorMessage = QStringLiteral("Detected %1 state hash mismatch(es) during trace replay.")
            .arg(rep.hashMismatches);
    }

    writeJsonAtomic(QDir(outputDir).filePath(QStringLiteral("replay_report.json")), rep.toJson());
    return rep;
}

} // namespace TubeCAD::Workspace
