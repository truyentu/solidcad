// src/app/SpatialCopilotAssistAndSidecar.cpp
// L1 Silent Assistant, L2 Contextual Auto-Complete & L3 Async Sidecar Process methods for SpatialCopilotController.
#include "SpatialCopilotController.h"

#include <TubeCAD/App/Commands/CadTransactionUndoCommand.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Workspace/ScanAnalyticQueryEngine.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUndoStack>
#include <QUuid>

namespace TubeCAD {

namespace {

double din3124SocketClearanceDiaMm(const QString& mSize)
{
    if (mSize == QLatin1String("M5")) return 11.5;
    if (mSize == QLatin1String("M6")) return 14.0;
    if (mSize == QLatin1String("M8")) return 18.5;
    if (mSize == QLatin1String("M10")) return 22.5;
    if (mSize == QLatin1String("M12")) return 25.5;
    if (mSize == QLatin1String("M16")) return 33.0;
    if (mSize == QLatin1String("M20")) return 40.0;
    return 20.0;
}

} // namespace

void SpatialCopilotController::evaluateSilentAssist()
{
    m_currentHint = {};
    if (level() == Workspace::CopilotLevel::L0_Offline || !m_workspace) {
        if (m_modeStrip) m_modeStrip->setSilentHint(m_currentHint);
        return;
    }

    if (m_boltHint.active) {
        m_currentHint = m_boltHint;
        if (m_modeStrip) m_modeStrip->setSilentHint(m_currentHint);
        return;
    }

    for (Model::Sketch* sk : m_workspace->partDocument().sketches()) {
        if (sk && !sk->conflictingConstraintIds().empty()) {
            m_currentHint.active = true;
            m_currentHint.kind = SilentHintKind::SolveSpaceConflict;
            m_currentHint.targetSketchId = sk->id();
            m_currentHint.targetConstraintId = sk->conflictingConstraintIds().back();
            m_currentHint.summaryText = QStringLiteral("⚡ Sketch #%1 Over-Constrained (%2)")
                .arg(sk->id())
                .arg(sk->conflictingConstraintIds().size());
            m_currentHint.actionLabel = QStringLiteral("1-Click Fix");
            if (m_modeStrip) m_modeStrip->setSilentHint(m_currentHint);
            return;
        }
    }

    const bool hasGeom = m_workspace->partDocument().bodyRegistry().activeCount() > 0 ||
                         !m_workspace->tubeAssembly().members().empty() ||
                         !m_workspace->sheetMetalAssembly().empty();
    if (hasGeom) {
        const auto vrep = Workspace::VerifierLoop::evaluateWorkspace(*m_workspace);
        for (const auto& d : vrep.diagnostics) {
            if (d.code.startsWith(QLatin1String("DFM_")) || d.severity == QLatin1String("WARN")) {
                m_currentHint.active = true;
                m_currentHint.kind = SilentHintKind::EarlyDfmWarning;
                m_currentHint.summaryText = QStringLiteral("⚠ %1: %2").arg(d.code, d.message.left(58));
                break;
            }
        }
    }

    if (m_modeStrip) m_modeStrip->setSilentHint(m_currentHint);
}

QString SpatialCopilotController::probeScanBoltSuggestion(const Eigen::Vector3d& worldPt, double searchRadiusMm)
{
    if (!m_workspace || level() == Workspace::CopilotLevel::L0_Offline) return {};
    Workspace::ScanQueryRequest req;
    req.kind = Workspace::ScanQueryKind::ExtractStud;
    req.seedPointWorld = worldPt;
    req.radiusMm = searchRadiusMm;

    auto res = Workspace::ScanAnalyticQueryEngine::execute(*m_workspace, req);
    if (!res.valid || res.suggestedThread.isEmpty()) {
        req.kind = Workspace::ScanQueryKind::FitCylinder;
        res = Workspace::ScanAnalyticQueryEngine::execute(*m_workspace, req);
    }
    if (!res.valid || res.suggestedThread.isEmpty()) return {};

    const double socketOd = din3124SocketClearanceDiaMm(res.suggestedThread);
    m_boltHint = {};
    m_boltHint.active = true;
    m_boltHint.kind = SilentHintKind::BoltSizeSuggestion;
    m_boltHint.suggestedBoltSize = res.suggestedThread;
    m_boltHint.summaryText = QStringLiteral("🔩 Scan Ø%1 mm → %2 (DIN 3124 Socket Ø%3 mm)")
        .arg(res.nominalDiaMm, 0, 'f', 1)
        .arg(res.suggestedThread)
        .arg(socketOd, 0, 'f', 1);
    evaluateSilentAssist();
    return res.suggestedThread;
}

void SpatialCopilotController::clearBoltSuggestion()
{
    m_boltHint = {};
    evaluateSilentAssist();
}

bool SpatialCopilotController::applyCurrentSilentHint()
{
    if (!m_currentHint.active || !m_workspace) return false;
    if (m_currentHint.kind == SilentHintKind::SolveSpaceConflict &&
        m_currentHint.targetSketchId > 0 && m_currentHint.targetConstraintId > 0) {
        Model::CadTransaction tx;
        tx.txId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        tx.actor = Model::CadActorKind::UserCard;
        tx.intentSummary = QStringLiteral("Resolve Sketch #%1 Constraint Conflict").arg(m_currentHint.targetSketchId);

        Model::PatchSketchOp patch;
        patch.sketchId = m_currentHint.targetSketchId;
        patch.summary = tx.intentSummary;
        Model::SketchSubOp sub;
        sub.kind = Model::SketchSubOpKind::RemoveConstraint;
        sub.targetId = m_currentHint.targetConstraintId;
        patch.subOps.push_back(sub);
        tx.ops.push_back(std::move(patch));

        if (m_undoStack) {
            auto* cmd = new App::CadTransactionUndoCommand(
                &m_workspace->partDocument(), std::move(tx),
                QStringLiteral("Fix Sketch Conflict"), m_recorder,
                [this]() {
                    if (m_syncViewsCb) m_syncViewsCb();
                    evaluateSilentAssist();
                },
                m_workspace);
            m_undoStack->push(cmd);
            return cmd->succeeded();
        }
    }
    return false;
}

bool SpatialCopilotController::proposeContextualAutoComplete()
{
    if (!m_workspace || !m_ipcBridge || level() < Workspace::CopilotLevel::L2_GhostAutoComplete) return false;

    auto& partDoc = m_workspace->partDocument();
    for (Model::Sketch* sk : partDoc.sketches()) {
        if (sk && sk->isClosed() && !partDoc.isSketchUsedByFeature(sk)) {
            Model::CadTransaction tx;
            tx.txId = QUuid::createUuid().toString(QUuid::WithoutBraces);
            tx.actor = Model::CadActorKind::AiCoPilot;
            tx.intentSummary = QStringLiteral("Auto-Extrude %1 (10 mm)")
                .arg(sk->name().isEmpty() ? QStringLiteral("Sketch") : sk->name());
            Model::CreateFeatureOp op;
            op.featureId = -100;
            op.typeId = QStringLiteral("solid.extrude");
            op.name = QStringLiteral("GhostExtrude");
            op.params.setObjectRef(QStringLiteral("sketchId"), sk->id());
            op.params.setLength(QStringLiteral("depthMm"), 10.0);
            tx.ops.push_back(std::move(op));
            return m_ipcBridge->buildAndStageGhostProposal(tx, Workspace::VerifyOptions{});
        }
    }

    if (m_workspace->tubeAssembly().members().size() >= 2) {
        bool anyUnnotched = false;
        for (const auto& tm : m_workspace->tubeAssembly().members()) {
            if (!tm.hasNotch) { anyUnnotched = true; break; }
        }
        if (anyUnnotched) {
            Model::CadTransaction tx;
            tx.txId = QUuid::createUuid().toString(QUuid::WithoutBraces);
            tx.actor = Model::CadActorKind::AiCoPilot;
            tx.intentSummary = QStringLiteral("Auto-Notch Intersecting Tubes (Laser ID)");
            Model::WorkspaceDomainOp op;
            op.domainTypeId = QStringLiteral("tube.auto_notch_all");
            op.name = QStringLiteral("AutoNotchLaserID");
            op.params.setString(QStringLiteral("wallMode"), QStringLiteral("InnerDiameter"));
            op.params.setLength(QStringLiteral("weldGapMm"), 0.5);
            tx.ops.push_back(std::move(op));
            return m_ipcBridge->buildAndStageGhostProposal(tx, Workspace::VerifyOptions{});
        }

        // L2 Rule 3: Notched tube corner with no Corner Gusset yet -> propose laser gusset
        bool hasGusset = false;
        for (const auto& b : partDoc.bodyRegistry().activeBodies()) {
            if (b.name.contains(QLatin1String("Gusset"), Qt::CaseInsensitive)) { hasGusset = true; break; }
        }
        if (!hasGusset) {
            int tubeAId = -1, tubeBId = -1;
            for (const auto& j : m_workspace->tubeAssembly().notchJoints()) {
                if (j.valid && j.branchMemberId > 0 && j.headerMemberId > 0 && j.branchMemberId != j.headerMemberId) {
                    tubeAId = j.branchMemberId; tubeBId = j.headerMemberId; break;
                }
            }
            if (tubeAId <= 0) {
                tubeAId = m_workspace->tubeAssembly().members()[0].id;
                tubeBId = m_workspace->tubeAssembly().members()[1].id;
            }
            Model::CadTransaction tx;
            tx.txId = QUuid::createUuid().toString(QUuid::WithoutBraces);
            tx.actor = Model::CadActorKind::AiCoPilot;
            tx.intentSummary = QStringLiteral("Auto-Gusset Corner (T%1 / T%2, 4 mm)").arg(tubeAId).arg(tubeBId);
            Model::WorkspaceDomainOp op;
            op.domainTypeId = QStringLiteral("tube.corner_gusset");
            op.name = QStringLiteral("GhostCornerGusset");
            op.params.setObjectRef(QStringLiteral("tubeAId"), tubeAId);
            op.params.setObjectRef(QStringLiteral("tubeBId"), tubeBId);
            op.params.setLength(QStringLiteral("legLengthMm"), 70.0);
            op.params.setLength(QStringLiteral("thicknessMm"), 4.0);
            op.params.setLength(QStringLiteral("weldGapMm"), 1.0);
            op.params.setLength(QStringLiteral("chamferNoseMm"), 10.0);
            tx.ops.push_back(std::move(op));
            if (m_ipcBridge->buildAndStageGhostProposal(tx, Workspace::VerifyOptions{})) return true;
        }
    }

    // L2 Rule 4: Open-ended tube with no EndCap yet -> propose Auto EndCap
    if (!m_workspace->tubeAssembly().members().empty()) {
        bool hasEndCap = false;
        for (const auto& b : partDoc.bodyRegistry().activeBodies()) {
            if (b.name.contains(QLatin1String("EndCap"), Qt::CaseInsensitive)) { hasEndCap = true; break; }
        }
        if (!hasEndCap) {
            const int tid = m_workspace->tubeAssembly().members().front().id;
            Model::CadTransaction tx;
            tx.txId = QUuid::createUuid().toString(QUuid::WithoutBraces);
            tx.actor = Model::CadActorKind::AiCoPilot;
            tx.intentSummary = QStringLiteral("Auto-EndCap Open End of Tube T%1 (4 mm)").arg(tid);
            Model::WorkspaceDomainOp op;
            op.domainTypeId = QStringLiteral("tube.end_cap");
            op.name = QStringLiteral("GhostEndCap");
            op.params.setObjectRef(QStringLiteral("tubeId"), tid);
            op.params.setString(QStringLiteral("endSelect"), QStringLiteral("Auto"));
            op.params.setLength(QStringLiteral("thicknessMm"), 4.0);
            tx.ops.push_back(std::move(op));
            if (m_ipcBridge->buildAndStageGhostProposal(tx, Workspace::VerifyOptions{})) return true;
        }
    }

    // L2 Rule 5: STL scan + user DatumPlane with no solid yet -> propose UpToStl mounting boss
    if (m_workspace->rawScanMesh() && !m_workspace->rawScanMesh()->empty() &&
        m_workspace->scanBvh() && !m_workspace->scanBvh()->empty() &&
        partDoc.bodyRegistry().activeCount() == 0 && !partDoc.referencePlanes().empty()) {
        const auto& pl = partDoc.referencePlanes().back();
        const auto pOrig = pl.plane.origin();
        const auto pNrm = pl.plane.normal();
        const Eigen::Vector3d orig(pOrig.x(), pOrig.y(), pOrig.z());
        const Eigen::Vector3d nrm = Eigen::Vector3d(pNrm.x(), pNrm.y(), pNrm.z()).normalized();
        bool flipDir = false;
        TubeCAD::Scan::ClosestPointHit hit;
        if (m_workspace->scanBvh()->closestPoint(m_workspace->scanState().transform.worldToRaw(orig), hit)) {
            const Eigen::Vector3d stlW = m_workspace->scanState().transform.rawToWorld(hit.position);
            flipDir = (stlW - orig).dot(nrm) < 0.0;
        }
        Model::CadTransaction tx;
        tx.txId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        tx.actor = Model::CadActorKind::AiCoPilot;
        tx.intentSummary = QStringLiteral("Auto-Boss UpToStl from %1").arg(pl.name);
        Model::CreateSketchOp skOp;
        skOp.sketchId = -101;
        skOp.name = QStringLiteral("GhostBossSketch");
        skOp.supportKind = QStringLiteral("ReferencePlane");
        skOp.referencePlaneId = pl.id;
        skOp.referencePlaneName = pl.name;
        skOp.plane = pl.plane;
        skOp.initialSnapshot.points.push_back({1, 0.0, 0.0, true});
        skOp.initialSnapshot.circles.push_back({2, 1, 18.0, false});
        skOp.initialSnapshot.nextEntityId = 3;
        tx.ops.push_back(std::move(skOp));
        Model::CreateFeatureOp exOp;
        exOp.featureId = -102;
        exOp.typeId = QStringLiteral("solid.extrude");
        exOp.name = QStringLiteral("GhostStlBoss");
        exOp.params.setObjectRef(QStringLiteral("sketchId"), -101);
        exOp.params.setEnum(QStringLiteral("directionMode"), QStringLiteral("UpToStl"));
        exOp.params.setLength(QStringLiteral("depthMm"), 30.0);
        exOp.params.setBool(QStringLiteral("flipDirection"), flipDir);
        tx.ops.push_back(std::move(exOp));
        if (m_ipcBridge->buildAndStageGhostProposal(tx, Workspace::VerifyOptions{})) return true;
    }
    return false;
}

bool SpatialCopilotController::submitCtrlKPrompt(const QString& prompt, const QString& modelSpec)
{
    if (prompt.trimmed().isEmpty()) return false;
    if (level() != Workspace::CopilotLevel::L3_GoalAgent) {
        setLevel(Workspace::CopilotLevel::L3_GoalAgent);
    }
    if (!m_ipcBridge || !m_ipcBridge->isListening()) {
        emit sidecarQueryFailed(QStringLiteral("Local IPC Bridge is not listening."));
        return false;
    }

    const QString pyExe = findPython3Executable();
    const QString workerExe = findWorkerExecutable();
    const QString sidecarCli = findSidecarCliScript();
    if (pyExe.isEmpty() || workerExe.isEmpty() || sidecarCli.isEmpty()) {
        emit sidecarQueryFailed(QStringLiteral("Missing Python3, tubecad_worker.exe, or sidecar_cli.py."));
        return false;
    }

    stopSidecarProcess();
    const std::uint64_t queryGen = ++m_queryGeneration;
    const QString effModel = modelSpec.trimmed().isEmpty() ? QStringLiteral("mock-deterministic") : modelSpec.trimmed();
    if (m_ctrlKPalette) {
        const QString waitMsg = effModel.startsWith(QLatin1String("antigravity"), Qt::CaseInsensitive)
            ? QStringLiteral("⟳ Waiting for Antigravity Live Bridge (debug_output/copilot_queue/)...")
            : QStringLiteral("⟳ Verifying candidate in C++ Sandbox Worker...");
        m_ctrlKPalette->setBusyState(true, waitMsg);
    }

    auto* proc = new QProcess(this);
    m_sidecarProcess = proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString binDir = QFileInfo(workerExe).absolutePath();
    env.insert(QStringLiteral("PATH"), binDir + QDir::listSeparator() + env.value(QStringLiteral("PATH")));
    proc->setProcessEnvironment(env);

    QStringList args{
        sidecarCli,
        QStringLiteral("--mode"), QStringLiteral("copilot-query"),
        QStringLiteral("--pipe"), m_ipcBridge->serverName(),
        QStringLiteral("--worker"), workerExe,
        QStringLiteral("--model"), effModel,
        QStringLiteral("--prompt"), prompt.trimmed()
    };
    if (!m_ipcBridge->sharedMemoryName().isEmpty()) {
        args << QStringLiteral("--shm-scan") << m_ipcBridge->sharedMemoryName();
    }
    QStringList focusList;
    for (const auto& s : m_ipcBridge->activeUserSelection()) {
        const QString h = s.handle.trimmed();
        const bool isTopoHandle = h.startsWith(QLatin1Char('B'), Qt::CaseInsensitive) ||
                                  h.startsWith(QLatin1Char('T'), Qt::CaseInsensitive) ||
                                  h.startsWith(QLatin1String("SM"), Qt::CaseInsensitive);
        if (!h.isEmpty() && isTopoHandle && !focusList.contains(h)) {
            focusList.append(h);
        }
    }
    if (!focusList.isEmpty()) {
        args << QStringLiteral("--focus-handles") << focusList.join(QLatin1Char(','));
    }

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc, queryGen](int exitCode, QProcess::ExitStatus status) {
        if (queryGen != m_queryGeneration) {
            proc->deleteLater();
            return;
        }
        const QString stdErr = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        if (m_ctrlKPalette) {
            if (status == QProcess::NormalExit && exitCode == 0 && hasActiveGhostPreview()) {
                m_ctrlKPalette->setBusyState(false, QStringLiteral("✓ Ghost Preview staged — Press Tab to Accept or Esc to Reject."));
                m_ctrlKPalette->hide();
            } else {
                const QString msg = stdErr.isEmpty() ? QStringLiteral("Candidate failed DFM/B-Rep verification.") : stdErr.left(140);
                m_ctrlKPalette->setBusyState(false, QStringLiteral("⚠ %1").arg(msg));
                emit sidecarQueryFailed(msg);
            }
        } else if (status != QProcess::NormalExit || exitCode != 0) {
            emit sidecarQueryFailed(stdErr.isEmpty() ? QStringLiteral("Sidecar exited with error.") : stdErr);
        }
        proc->deleteLater();
    });

    proc->start(pyExe, args);
    return true;
}

QString SpatialCopilotController::findPython3Executable()
{
    const QString envPy = qEnvironmentVariable("TUBECAD_PYTHON_EXECUTABLE").trimmed();
    if (!envPy.isEmpty() && QFileInfo::exists(envPy)) return envPy;

    const QString venvPy = QDir::home().filePath(
        QStringLiteral(".gemini/antigravity/plugin_data/brand-dev-kit/inspire-venv/Scripts/python.exe"));
    if (QFileInfo::exists(venvPy)) return venvPy;

    for (QDir d : {QDir(QCoreApplication::applicationDirPath()), QDir::current()}) {
        for (int i = 0; i < 6; ++i) {
            const QString bootPy = d.filePath(QStringLiteral("out/wasm-sdk/toolchain/bootstrap-python/python.exe"));
            if (QFileInfo::exists(bootPy)) return bootPy;
            if (!d.cdUp()) break;
        }
    }

    for (const QString& name : {QStringLiteral("python"), QStringLiteral("python3")}) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty() && !found.contains(QLatin1String("WindowsApps"), Qt::CaseInsensitive)) {
            return found;
        }
    }
    return {};
}

QString SpatialCopilotController::findWorkerExecutable()
{
    const QDir appDir(QCoreApplication::applicationDirPath());
    const QString w = appDir.filePath(QStringLiteral("tubecad_worker.exe"));
    if (QFileInfo::exists(w)) return w;
    const QString fallback = QDir::current().filePath(QStringLiteral("out/vscode-build/bin/Release/tubecad_worker.exe"));
    return QFileInfo::exists(fallback) ? fallback : QString();
}

QString SpatialCopilotController::findSidecarCliScript()
{
    for (QDir d : {QDir(QCoreApplication::applicationDirPath()), QDir::current()}) {
        for (int i = 0; i < 6; ++i) {
            const QString cand = d.filePath(QStringLiteral("tools/tubecad-ai-sidecar/sidecar_cli.py"));
            if (QFileInfo::exists(cand)) return cand;
            if (!d.cdUp()) break;
        }
    }
    return {};
}

void SpatialCopilotController::archivePendingQueueForPid(qint64 killedPid)
{
    if (killedPid <= 0) return;
    QString queueDir = qEnvironmentVariable("TUBECAD_COPILOT_QUEUE_DIR").trimmed();
    if (queueDir.isEmpty()) {
        const QString cliPath = findSidecarCliScript();
        if (!cliPath.isEmpty()) {
            QDir repoDir = QFileInfo(cliPath).absoluteDir();
            if (repoDir.cdUp() && repoDir.cdUp()) {
                queueDir = repoDir.filePath(QStringLiteral("debug_output/copilot_queue"));
            }
        }
        if (queueDir.isEmpty()) {
            queueDir = QDir::current().filePath(QStringLiteral("debug_output/copilot_queue"));
        }
    }
    const QDir pendingDir(QDir(queueDir).filePath(QStringLiteral("pending")));
    if (!pendingDir.exists()) return;
    const QString completedPath = QDir(queueDir).filePath(QStringLiteral("completed"));
    QDir().mkpath(completedPath);
    for (const QFileInfo& fi : pendingDir.entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
        QFile f(fi.absoluteFilePath());
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
        f.close();
        if (obj.value(QStringLiteral("sidecarPid")).toInteger(-1) == killedPid) {
            const QString dst = QDir(completedPath).filePath(fi.completeBaseName() + QStringLiteral("_cancelled.json"));
            QFile::remove(dst);
            QFile::rename(fi.absoluteFilePath(), dst);
        }
    }
}

void SpatialCopilotController::syncLiveSessionManifest(bool forceInactive)
{
    QString queueDir = qEnvironmentVariable("TUBECAD_COPILOT_QUEUE_DIR").trimmed();
    if (queueDir.isEmpty()) {
        const QString cliPath = findSidecarCliScript();
        if (!cliPath.isEmpty()) {
            QDir repoDir = QFileInfo(cliPath).absoluteDir();
            if (repoDir.cdUp() && repoDir.cdUp()) {
                queueDir = repoDir.filePath(QStringLiteral("debug_output/copilot_queue"));
            }
        }
        if (queueDir.isEmpty()) {
            queueDir = QDir::current().filePath(QStringLiteral("debug_output/copilot_queue"));
        }
    }

    const QString manifestPath = QDir(queueDir).filePath(QStringLiteral("live_session.json"));
    const bool active = !forceInactive &&
                        m_ipcBridge != nullptr &&
                        m_ipcBridge->isListening() &&
                        level() >= Workspace::CopilotLevel::L2_GhostAutoComplete;

    if (!active && !QFileInfo::exists(manifestPath)) {
        return; // Keep L0/L1 zero-touch on disk when never activated
    }
    if (!active && QFileInfo::exists(manifestPath)) {
        QFile prevF(manifestPath);
        if (prevF.open(QIODevice::ReadOnly)) {
            const QJsonObject prevObj = QJsonDocument::fromJson(prevF.readAll()).object();
            prevF.close();
            const qint64 ownerPid = prevObj.value(QStringLiteral("pid")).toInteger(-1);
            const QString ownerPipe = prevObj.value(QStringLiteral("pipeName")).toString().trimmed();
            if (prevObj.value(QStringLiteral("active")).toBool(false) &&
                ownerPid > 0 && ownerPid != QCoreApplication::applicationPid() && !ownerPipe.isEmpty()) {
                QLocalSocket probe;
                probe.connectToServer(ownerPipe);
                if (probe.waitForConnected(40)) {
                    probe.abort();
                    return; // Preserve active manifest owned by another live TubeCAD.exe instance
                }
            }
        }
    }

    QDir().mkpath(queueDir);
    QSaveFile sf(manifestPath);
    if (!sf.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return;
    }
    const Workspace::CopilotLevel effectiveLvl =
        forceInactive ? Workspace::CopilotLevel::L0_Offline : level();
    const QJsonObject payload{
        {QStringLiteral("active"), active},
        {QStringLiteral("pid"), QCoreApplication::applicationPid()},
        {QStringLiteral("level"), Workspace::copilotLevelDisplayName(effectiveLvl)},
        {QStringLiteral("pipeName"), active ? m_ipcBridge->serverName() : QString()},
        {QStringLiteral("sharedMemoryName"), active ? m_ipcBridge->sharedMemoryName() : QString()},
        {QStringLiteral("updatedAtUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}
    };
    sf.write(QJsonDocument(payload).toJson(QJsonDocument::Indented));
    sf.commit();
}

} // namespace TubeCAD
