// tests/Unit/test_p0_copilot_escape_ux.cpp
// Phase P0-4 Regression Test:
//   - MainWindow::onEscapePressed() priority routing via SpatialCopilotController::handleEscapeShortcut()
//     closes Ctrl+K first, then rejects Ghost Preview & records ghost_rejected DPO trace even when viewport has focus
//   - Push Mode staging (onStageGhostFromBridge via LocalIpcBridge) refreshes status bar immediately
//   - Negative Control: handleEscapeShortcut() returns false when idle so fallback Escape handling runs

#include "../Support/RequireAssertions.h"

#include "app/SpatialCopilotController.h"

#include <TubeCAD/App/Commands/CadTransactionUndoCommand.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/FlightRecorder.h>
#include <TubeCAD/Workspace/LocalIpcBridge.h>

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLocalSocket>
#include <QMainWindow>
#include <QShortcut>
#include <QTemporaryDir>
#include <QUndoStack>
#include <QWidget>

#include <cassert>
#include <iostream>

using namespace TubeCAD;

namespace {

QByteArray packMcp(const QJsonObject& payload)
{
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    return QByteArray("Content-Length: ") + QByteArray::number(body.size()) + "\r\n\r\n" + body;
}

QJsonObject sendLocalPipeRpc(QLocalSocket& sock, int id, const QString& method, const QJsonObject& params)
{
    const QByteArray frame = packMcp(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("method"), method},
        {QStringLiteral("params"), params}
    });
    sock.write(frame);
    sock.flush();

    QByteArray buf;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 15000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (sock.bytesAvailable() > 0) buf.append(sock.readAll());
        const int sep = buf.indexOf("\r\n\r\n");
        if (sep > 0) {
            const QByteArray hdr = buf.left(sep);
            int contentLen = -1;
            for (const QByteArray& line : hdr.split('\n')) {
                const QByteArray trimmed = line.trimmed();
                if (trimmed.toLower().startsWith("content-length:")) {
                    contentLen = trimmed.mid(15).trimmed().toInt();
                }
            }
            assert(contentLen > 0);
            if (buf.size() >= sep + 4 + contentLen) {
                return QJsonDocument::fromJson(buf.mid(sep + 4, contentLen)).object();
            }
        }
    }
    assert(false && "Timed out waiting for LocalIpcBridge response");
    return {};
}

Model::CadTransaction buildSimplePlateTx(const QString& txId, double depthMm)
{
    Model::CadTransaction tx;
    tx.txId = txId;
    tx.actor = Model::CadActorKind::AiCoPilot;
    tx.intentSummary = QStringLiteral("Push Mode Flange %1mm").arg(depthMm, 0, 'f', 0);

    Model::Sketch sk(1, Geometry::Plane::XY());
    auto* p0 = sk.addPoint(-25.0, -20.0);
    auto* p1 = sk.addPoint(25.0, -20.0);
    auto* p2 = sk.addPoint(25.0, 20.0);
    auto* p3 = sk.addPoint(-25.0, 20.0);
    sk.addLine(p0, p1); sk.addLine(p1, p2); sk.addLine(p2, p3); sk.addLine(p3, p0);

    Model::CreateSketchOp csk;
    csk.sketchId = -101;
    csk.name = QStringLiteral("PushSk");
    csk.supportKind = QStringLiteral("Plane");
    csk.plane = Geometry::Plane::XY();
    csk.initialSnapshot = Model::SketchStateSnapshot::capture(sk);
    tx.ops.push_back(csk);

    Model::CreateFeatureOp ext;
    ext.featureId = -102;
    ext.typeId = QStringLiteral("solid.extrude");
    ext.name = QStringLiteral("PushPlate");
    ext.params.setObjectRef(QStringLiteral("sketchId"), -101);
    ext.params.setLength(QStringLiteral("depthMm"), depthMm);
    tx.ops.push_back(ext);
    return tx;
}

void testEscapeShortcutAndPushModeStatusBar()
{
    std::cout << "[P0-4] MainWindow::onEscapePressed() -> SpatialCopilotController::handleEscapeShortcut() + Push Status Bar...\n";
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const QString tracePath = tmpDir.filePath(QStringLiteral("p0_escape_dpo.tctrace.jsonl"));

    Model::PartDocument partDoc;
    Workspace::CadWorkspaceDocument wsDoc(&partDoc);
    Workspace::FlightRecorder recorder(tracePath, true);
    wsDoc.setFlightRecorder(&recorder);
    QUndoStack undoStack;

    QMainWindow mw;
    auto* viewportHost = new QWidget(&mw);
    viewportHost->resize(1024, 680);
    mw.setCentralWidget(viewportHost);
    mw.resize(1024, 680);
    mw.show();
    QCoreApplication::processEvents();

    // Parent SpatialCopilotController directly to QMainWindow exactly as WorkspaceStage2BWiring.cpp does
    auto* copilot = new SpatialCopilotController(&wsDoc, &undoStack, &recorder, viewportHost, nullptr, &mw);

    QString lastStatus;
    copilot->setStatusMessageCallback([&](const QString& msg) { lastStatus = msg; });

    int rejectedCount = 0;
    QObject::connect(copilot, &SpatialCopilotController::ghostProposalRejected, [&]() { ++rejectedCount; });

    // Wire exact MainWindow::onEscapePressed() priority chain onto QShortcut(Qt::Key_Escape)
    int fallbackEscapeCalls = 0;
    auto mainWindowOnEscapePressed = [&]() {
        if (auto* cop = mw.findChild<SpatialCopilotController*>(); cop && cop->handleEscapeShortcut()) {
            return;
        }
        ++fallbackEscapeCalls;
    };
    auto* escShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), &mw);
    QObject::connect(escShortcut, &QShortcut::activated, &mw, mainWindowOnEscapePressed);

    // Negative Control: when idle (no Ctrl+K, no Ghost), handleEscapeShortcut() returns false -> fallback runs!
    assert(!copilot->handleEscapeShortcut());
    emit escShortcut->activated();
    assert(fallbackEscapeCalls == 1);

    // Activate L2 Push Mode and connect LocalIpcBridge NamedPipe
    copilot->setLevel(Workspace::CopilotLevel::L2_GhostAutoComplete);
    assert(copilot->ipcBridge()->isListening());

    QLocalSocket sock;
    sock.connectToServer(copilot->ipcBridge()->serverName());
    assert(sock.waitForConnected(5000));

    // Push Ghost #1 -> verify status bar updates immediately!
    const auto tx1 = buildSimplePlateTx(QStringLiteral("p0-push-ghost-1"), 10.0);
    const QJsonObject resp1 = sendLocalPipeRpc(sock, 1, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
        {QStringLiteral("transaction"), tx1.toJson()},
        {QStringLiteral("stageMode"), QStringLiteral("GhostPreview")}
    });
    assert(resp1.value(QStringLiteral("result")).toObject().value(QStringLiteral("staged")).toBool() == true);
    assert(copilot->hasActiveGhostPreview());
    assert(lastStatus.contains(QLatin1String("Ghost Preview Staged")));
    assert(lastStatus.contains(QLatin1String("Push Mode Flange 10mm")));

    // Focus viewport & fire MainWindow Escape shortcut -> rejects Ghost #1, NO fallback mode reset!
    viewportHost->setFocus();
    emit escShortcut->activated();
    assert(!copilot->hasActiveGhostPreview());
    assert(rejectedCount == 1);
    assert(fallbackEscapeCalls == 1);
    assert(lastStatus.contains(QLatin1String("Dismissed Ghost Preview")));

    // Push Ghost #2 right after rejection -> status bar MUST refresh away from stale "Dismissed Ghost Preview..."!
    const auto tx2 = buildSimplePlateTx(QStringLiteral("p0-push-ghost-2"), 12.0);
    const QJsonObject resp2 = sendLocalPipeRpc(sock, 2, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
        {QStringLiteral("transaction"), tx2.toJson()},
        {QStringLiteral("stageMode"), QStringLiteral("GhostPreview")}
    });
    assert(resp2.value(QStringLiteral("result")).toObject().value(QStringLiteral("staged")).toBool() == true);
    assert(copilot->hasActiveGhostPreview());
    assert(lastStatus.contains(QLatin1String("Ghost Preview Staged")));
    assert(!lastStatus.contains(QLatin1String("Dismissed")));

    // Open Ctrl+K palette while Ghost #2 is active -> 1st Esc closes Ctrl+K (keeps Ghost), 2nd Esc rejects Ghost!
    copilot->openCtrlKPalette();
    assert(copilot->ctrlKPaletteWidget()->isVisible());

    // Negative Control: Esc pressed while a popup widget (e.g. model QComboBox dropdown) is open MUST NOT hijack Esc!
    if (auto* combo = copilot->ctrlKPaletteWidget()->findChild<QComboBox*>(QStringLiteral("CopilotModelCombo"))) {
        combo->showPopup();
        QCoreApplication::processEvents();
        if (QWidget* popup = QApplication::activePopupWidget()) {
            QKeyEvent popupEsc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(popup, &popupEsc);
            QCoreApplication::processEvents();
            assert(copilot->ctrlKPaletteWidget()->isVisible());
            assert(copilot->hasActiveGhostPreview());
        }
        combo->hidePopup();
        QCoreApplication::processEvents();
    }

    emit escShortcut->activated();
    assert(!copilot->ctrlKPaletteWidget()->isVisible());
    assert(copilot->hasActiveGhostPreview()); // Ghost preserved while closing Ctrl+K!
    assert(rejectedCount == 1);

    emit escShortcut->activated();
    assert(!copilot->hasActiveGhostPreview());
    assert(rejectedCount == 2);
    assert(fallbackEscapeCalls == 1);

    // Also verify real QKeyEvent(Key_Escape) path through eventFilter rejects staged Ghost #3!
    const auto tx3 = buildSimplePlateTx(QStringLiteral("p0-push-ghost-3"), 14.0);
    const QJsonObject resp3 = sendLocalPipeRpc(sock, 3, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
        {QStringLiteral("transaction"), tx3.toJson()},
        {QStringLiteral("stageMode"), QStringLiteral("GhostPreview")}
    });
    assert(resp3.value(QStringLiteral("result")).toObject().value(QStringLiteral("staged")).toBool() == true);
    assert(copilot->hasActiveGhostPreview());
    QKeyEvent realEsc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(viewportHost, &realEsc);
    assert(!copilot->hasActiveGhostPreview());
    assert(rejectedCount == 3);

    // User subsequently commits chosen alternative -> FlightRecorder MUST record ghost_rejected_or_tuned DPO pair!
    Model::CadTransaction userTx = buildSimplePlateTx(QStringLiteral("p0-user-chosen-16mm"), 16.0);
    userTx.actor = Model::CadActorKind::UserCard;
    undoStack.push(new App::CadTransactionUndoCommand(&partDoc, userTx, QStringLiteral("User Plate 16mm"), &recorder, {}, &wsDoc));
    recorder.flush();
    assert(recorder.dpoPairCount() >= 1);

    QFile tf(tracePath);
    assert(tf.open(QIODevice::ReadOnly | QIODevice::Text));
    const QByteArray bytes = tf.readAll();
    assert(bytes.contains("ghost_rejected_or_tuned"));
    assert(bytes.contains("p0-push-ghost-3"));
    assert(bytes.contains("p0-user-chosen-16mm"));

    sock.disconnectFromServer();
    copilot->setLevel(Workspace::CopilotLevel::L0_Offline);
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("offscreen"));
    QTemporaryDir isolatedQueueDir;
    assert(isolatedQueueDir.isValid());
    qputenv("TUBECAD_COPILOT_QUEUE_DIR", isolatedQueueDir.path().toUtf8());

    QApplication app(argc, argv);
    testEscapeShortcutAndPushModeStatusBar();
    std::cout << "[P0CopilotEscapeUxTest] ALL POSITIVE & NEGATIVE CONTROLS PASSED!\n";
    return 0;
}
