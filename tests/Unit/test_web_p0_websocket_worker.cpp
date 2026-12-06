// tests/Unit/test_web_p0_websocket_worker.cpp
// TDD Suite 4 for Web-P0: RFC 6455 WebSocketRpcServer + SandboxRpcWebMethods + tubecad_worker.exe --mode=web-ws.

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Workspace/SandboxRpcEngine.h>
#include <TubeCAD/Workspace/TcmsFormatV1.h>
#include <TubeCAD/Workspace/WebSceneTessellator.h>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QUrl>

#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <map>
#include <vector>

namespace {

using namespace TubeCAD;

struct WsFrame {
    bool fin = true;
    std::uint8_t opcode = 0U;
    QByteArray payload;
};

QByteArray encodeMaskedClientFrame(std::uint8_t opcode,
                                   const QByteArray& payload,
                                   bool fin = true,
                                   bool masked = true)
{
    QByteArray out;
    out.append(static_cast<char>((fin ? 0x80U : 0x00U) | (opcode & 0x0FU)));
    const std::uint64_t len = static_cast<std::uint64_t>(payload.size());
    const std::uint8_t maskBit = masked ? 0x80U : 0x00U;
    if (len <= 125ULL) {
        out.append(static_cast<char>(maskBit | static_cast<std::uint8_t>(len)));
    } else if (len <= 65535ULL) {
        out.append(static_cast<char>(maskBit | 126U));
        out.append(static_cast<char>((len >> 8) & 0xFFU));
        out.append(static_cast<char>(len & 0xFFU));
    } else {
        out.append(static_cast<char>(maskBit | 127U));
        for (int shift = 56; shift >= 0; shift -= 8) {
            out.append(static_cast<char>((len >> shift) & 0xFFU));
        }
    }
    if (masked) {
        const std::uint8_t maskKey[4] = {0x37U, 0xFAU, 0x21U, 0x3DU};
        out.append(reinterpret_cast<const char*>(maskKey), 4);
        const int oldSize = out.size();
        out.resize(oldSize + payload.size());
        const auto* src = reinterpret_cast<const std::uint8_t*>(payload.constData());
        auto* dst = reinterpret_cast<std::uint8_t*>(out.data() + oldSize);
        for (qsizetype i = 0; i < payload.size(); ++i) {
            dst[i] = src[i] ^ maskKey[i & 3];
        }
    } else {
        out.append(payload);
    }
    return out;
}

bool tryPopServerFrame(QByteArray& recvBuf, WsFrame& outFrame)
{
    if (recvBuf.size() < 2) return false;
    const auto* b = reinterpret_cast<const std::uint8_t*>(recvBuf.constData());
    const bool fin = (b[0] & 0x80U) != 0U;
    const std::uint8_t opcode = b[0] & 0x0FU;
    const bool masked = (b[1] & 0x80U) != 0U;
    assert(!masked); // RFC 6455 §5.1: Server -> Client frames MUST NEVER be masked!

    std::uint64_t len = b[1] & 0x7FU;
    qsizetype hdrLen = 2;
    if (len == 126ULL) {
        if (recvBuf.size() < 4) return false;
        len = (static_cast<std::uint64_t>(b[2]) << 8) | static_cast<std::uint64_t>(b[3]);
        hdrLen = 4;
    } else if (len == 127ULL) {
        if (recvBuf.size() < 10) return false;
        len = 0ULL;
        for (int i = 2; i < 10; ++i) len = (len << 8) | static_cast<std::uint64_t>(b[i]);
        hdrLen = 10;
    }
    if (static_cast<std::uint64_t>(recvBuf.size()) < static_cast<std::uint64_t>(hdrLen) + len) {
        return false;
    }
    outFrame.fin = fin;
    outFrame.opcode = opcode;
    outFrame.payload = recvBuf.mid(hdrLen, static_cast<qsizetype>(len));
    recvBuf.remove(0, hdrLen + static_cast<qsizetype>(len));
    return true;
}

WsFrame readNextServerFrame(QTcpSocket& sock, QByteArray& recvBuf, int timeoutMs = 15000)
{
    WsFrame f;
    QElapsedTimer timer;
    timer.start();
    while (!tryPopServerFrame(recvBuf, f)) {
        assert(timer.elapsed() < timeoutMs);
        if (sock.bytesAvailable() == 0) {
            sock.waitForReadyRead(250);
        }
        recvBuf.append(sock.readAll());
    }
    return f;
}

std::pair<WsFrame, WsFrame> readBinaryThenTextPair(QTcpSocket& sock, QByteArray& recvBuf)
{
    const WsFrame first = readNextServerFrame(sock, recvBuf);
    if (first.opcode != 0x2U) {
        std::cerr << "Expected Binary frame (0x2) first, got opcode=" << int(first.opcode)
                  << " payload=" << first.payload.toStdString() << std::endl;
        assert(first.opcode == 0x2U);
    }
    const WsFrame second = readNextServerFrame(sock, recvBuf);
    assert(second.opcode == 0x1U);
    return {first, second};
}

QByteArray readHttpHeaders(QTcpSocket& sock, QByteArray& leftoverOut, int timeoutMs = 8000)
{
    QByteArray buf;
    QElapsedTimer timer;
    timer.start();
    while (!buf.contains("\r\n\r\n")) {
        assert(timer.elapsed() < timeoutMs);
        if (sock.bytesAvailable() == 0 && sock.state() == QAbstractSocket::ConnectedState) {
            sock.waitForReadyRead(250);
        }
        const QByteArray got = sock.readAll();
        if (got.isEmpty() && sock.state() != QAbstractSocket::ConnectedState) break;
        buf.append(got);
    }
    const qsizetype idx = buf.indexOf("\r\n\r\n");
    if (idx >= 0) {
        leftoverOut = buf.mid(idx + 4);
        return buf.left(idx + 4);
    }
    leftoverOut.clear();
    return buf;
}

QByteArray performRawHttpUpgrade(const QString& host,
                                 quint16 port,
                                 const QString& targetPath,
                                 const QString& originHeader,
                                 const QString& secKey,
                                 QTcpSocket& sock,
                                 QByteArray& leftoverOut)
{
    sock.connectToHost(host, port);
    assert(sock.waitForConnected(5000));

    QByteArray req = "GET " + targetPath.toUtf8() + " HTTP/1.1\r\n";
    req += "Host: " + host.toUtf8() + ":" + QByteArray::number(port) + "\r\n";
    req += "Upgrade: websocket\r\n";
    req += "Connection: Upgrade\r\n";
    req += "Sec-WebSocket-Key: " + secKey.toUtf8() + "\r\n";
    req += "Sec-WebSocket-Version: 13\r\n";
    if (!originHeader.isEmpty()) {
        req += "Origin: " + originHeader.toUtf8() + "\r\n";
    }
    req += "\r\n";

    sock.write(req);
    assert(sock.waitForBytesWritten(5000));
    return readHttpHeaders(sock, leftoverOut);
}

QJsonObject buildBracketAndNotchedTubeTxJson()
{
    // Build flat plate B1 (120 x 80 x 8 mm) with Ø12 mm bolt hole (fully constrained so S_parametric == 1.0!)
    Model::Sketch tmpSk(1, Geometry::Plane::XY());
    auto* p0 = tmpSk.addPoint(0.0, 0.0);
    auto* p1 = tmpSk.addPoint(120.0, 0.0);
    auto* p2 = tmpSk.addPoint(120.0, 80.0);
    auto* p3 = tmpSk.addPoint(0.0, 80.0);
    auto* l0 = tmpSk.addLine(p0, p1);
    auto* l1 = tmpSk.addLine(p1, p2);
    auto* l2 = tmpSk.addLine(p2, p3);
    auto* l3 = tmpSk.addLine(p3, p0);
    auto* hc = tmpSk.addPoint(40.0, 40.0);
    auto* cir = tmpSk.addCircle(hc, 6.0);

    tmpSk.addFixedConstraint(p0->id());
    tmpSk.addHorizontalConstraint(l0->id());
    tmpSk.addVerticalConstraint(l1->id());
    tmpSk.addHorizontalConstraint(l2->id());
    tmpSk.addVerticalConstraint(l3->id());
    tmpSk.addDistanceConstraint(p0->id(), p1->id(), 120.0);
    tmpSk.addDistanceConstraint(p1->id(), p2->id(), 80.0);
    tmpSk.addFixedConstraint(hc->id());
    tmpSk.addRadiusConstraint(cir->id(), 6.0);
    assert(tmpSk.recompute() && tmpSk.degreesOfFreedom() == 0);
    assert(tmpSk.closedProfiles().size() == 1ULL && tmpSk.closedProfiles()[0].innerHoleLoops.size() == 1ULL);

    Model::CadTransaction tx;
    tx.actor = Model::CadActorKind::AiCoPilot;
    tx.intentSummary = QStringLiteral("Build flat plate B1 + BentTube T1 + Notched branch T2");

    Model::CreateSketchOp skOp;
    skOp.sketchId = -101;
    skOp.name = QStringLiteral("PlateSketch");
    skOp.supportKind = QStringLiteral("Plane");
    skOp.plane = Geometry::Plane::XY();
    skOp.initialSnapshot = Model::SketchStateSnapshot::capture(tmpSk);
    tx.ops.push_back(skOp);

    Model::CreateFeatureOp extOp;
    extOp.featureId = -102;
    extOp.typeId = QStringLiteral("solid.extrude");
    extOp.name = QStringLiteral("FlatMountPlate");
    extOp.params.setObjectRef(QStringLiteral("sketchId"), -101);
    extOp.params.setLength(QStringLiteral("depthMm"), 8.0);
    tx.ops.push_back(extOp);

    Model::WorkspaceDomainOp t1Op;
    t1Op.domainTypeId = QStringLiteral("tube.bent_member");
    t1Op.name = QStringLiteral("MainBentHeader");
    t1Op.params.setString(QStringLiteral("role"), QStringLiteral("MainHoop"));
    t1Op.params.setVec3List(QStringLiteral("piPoints"), {
        Eigen::Vector3d(0.0, 260.0, 0.0),
        Eigen::Vector3d(320.0, 260.0, 0.0),
        Eigen::Vector3d(320.0, 260.0, 260.0)
    });
    t1Op.params.setLength(QStringLiteral("outerDiameterMm"), 42.4);
    t1Op.params.setLength(QStringLiteral("wallThicknessMm"), 2.6);
    t1Op.params.setLength(QStringLiteral("clrMm"), 95.0);
    t1Op.params.setLength(QStringLiteral("minClampLengthMm"), 65.0);
    tx.ops.push_back(t1Op);

    Model::WorkspaceDomainOp t2Op;
    t2Op.domainTypeId = QStringLiteral("tube.cut_weld_member");
    t2Op.name = QStringLiteral("CrossBranch");
    t2Op.params.setString(QStringLiteral("role"), QStringLiteral("CrossBar"));
    t2Op.params.setVec3(QStringLiteral("startPoint"), Eigen::Vector3d(130.0, 260.0, 0.0));
    t2Op.params.setVec3(QStringLiteral("endPoint"), Eigen::Vector3d(130.0, 440.0, 0.0));
    t2Op.params.setLength(QStringLiteral("outerDiameterMm"), 33.7);
    t2Op.params.setLength(QStringLiteral("wallThicknessMm"), 2.3);
    tx.ops.push_back(t2Op);

    Model::WorkspaceDomainOp notchOp;
    notchOp.domainTypeId = QStringLiteral("tube.notch");
    notchOp.name = QStringLiteral("NotchT2ToT1");
    notchOp.params.setInt(QStringLiteral("branchId"), 2);
    notchOp.params.setInt(QStringLiteral("headerId"), 1);
    notchOp.params.setString(QStringLiteral("notchType"), QStringLiteral("Cope"));
    notchOp.params.setString(QStringLiteral("wallMode"), QStringLiteral("InnerDiameter"));
    tx.ops.push_back(notchOp);

    return tx.toJson();
}

std::vector<uint8_t> buildMiniBinaryStl(uint32_t triCount)
{
    std::vector<uint8_t> bytes(84ULL + 50ULL * static_cast<size_t>(triCount), 0U);
    std::memcpy(bytes.data(), "mini_ws_stl", 11);
    bytes[80] = static_cast<uint8_t>(triCount & 0xFFU);
    bytes[81] = static_cast<uint8_t>((triCount >> 8) & 0xFFU);
    for (uint32_t i = 0; i < triCount; ++i) {
        const float ox = static_cast<float>(i) * 5.0f;
        const float rec[12] = {
            0.0f, 0.0f, 1.0f,
            ox, -150.0f, -20.0f,
            ox + 3.0f, -150.0f, -20.0f,
            ox, -147.0f, -20.0f
        };
        std::memcpy(bytes.data() + 84ULL + static_cast<size_t>(i) * 50ULL, rec, 48ULL);
    }
    return bytes;
}

void testCliNonLoopbackGuardNegative()
{
    std::cout << "[Web-P0 T4.0] Negative 5: --mode=web-ws --host=0.0.0.0 without --allow-lan exits with code 1...\n";
    QProcess proc;
    proc.start(QStringLiteral(TUBECAD_WORKER_EXE),
               QStringList{QStringLiteral("--mode=web-ws"), QStringLiteral("--host=0.0.0.0"), QStringLiteral("--port=0")});
    assert(proc.waitForStarted(5000));
    assert(proc.waitForFinished(5000));
    assert(proc.exitStatus() == QProcess::NormalExit);
    assert(proc.exitCode() == 1);
}

void testEndToEndWebSocketWorkerAndSecurityNegatives()
{
    std::cout << "[Web-P0 T4.1] Spawning tubecad_worker.exe --mode=web-ws --port=0...\n";
    QProcess worker;
    worker.setProcessChannelMode(QProcess::SeparateChannels);
    worker.start(QStringLiteral(TUBECAD_WORKER_EXE),
                 QStringList{
                     QStringLiteral("--mode=web-ws"),
                     QStringLiteral("--port=0"),
                     QStringLiteral("--parent-pid=%1").arg(QCoreApplication::applicationPid())
                 });
    assert(worker.waitForStarted(5000));

    QByteArray stdoutBuf;
    QElapsedTimer bootTimer;
    bootTimer.start();
    while (!stdoutBuf.contains('\n')) {
        assert(bootTimer.elapsed() < 8000);
        if (worker.bytesAvailable() == 0) {
            worker.waitForReadyRead(200);
        }
        stdoutBuf.append(worker.readAllStandardOutput());
        if (worker.state() != QProcess::Running && !stdoutBuf.contains('\n')) break;
    }
    const QByteArray firstLine = stdoutBuf.left(stdoutBuf.indexOf('\n')).trimmed();
    const QJsonObject listenInfo = QJsonDocument::fromJson(firstLine).object();
    assert(listenInfo.value(QStringLiteral("status")).toString() == QLatin1String("listening"));
    assert(listenInfo.value(QStringLiteral("mode")).toString() == QLatin1String("web-ws"));

    const QString host = listenInfo.value(QStringLiteral("host")).toString();
    const quint16 port = static_cast<quint16>(listenInfo.value(QStringLiteral("port")).toInt(0));
    const QString token = listenInfo.value(QStringLiteral("token")).toString();
    assert(host == QLatin1String("127.0.0.1"));
    assert(port > 0);
    assert(token.size() >= 32);

    // === Negative 1: CSWSH Origin https://malicious.site -> HTTP/1.1 403 Forbidden ===
    {
        std::cout << "[Web-P0 T4.2] Negative 1: Origin: https://malicious.site -> 403 Forbidden...\n";
        QTcpSocket badOriginSock;
        QByteArray left;
        const QByteArray hdr = performRawHttpUpgrade(
            host, port, QStringLiteral("/?token=") + token,
            QStringLiteral("https://malicious.site"),
            QStringLiteral("dGhlIHNhbXBsZSBub25jZQ=="),
            badOriginSock, left);
        assert(hdr.startsWith("HTTP/1.1 403"));
        badOriginSock.close();

        // Duplicate Origin header smuggling (evil + localhost) -> 403 Forbidden
        QTcpSocket dupOrigSock;
        dupOrigSock.connectToHost(host, port);
        assert(dupOrigSock.waitForConnected(3000));
        dupOrigSock.write(("GET /?token=" + token +
                           " HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                           "Origin: https://evil.example\r\nOrigin: http://localhost:5173\r\n"
                           "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n").toUtf8());
        assert(dupOrigSock.waitForReadyRead(3000));
        assert(dupOrigSock.readAll().startsWith("HTTP/1.1 403"));
        dupOrigSock.close();

        // Split Connection headers (RFC 7230 §3.2.2) -> 101 Switching Protocols
        QTcpSocket splitConnSock;
        splitConnSock.connectToHost(host, port);
        assert(splitConnSock.waitForConnected(3000));
        splitConnSock.write(("GET /?token=" + token +
                             " HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\n"
                             "Connection: Upgrade\r\nConnection: keep-alive\r\nOrigin: http://localhost:5173\r\n"
                             "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n").toUtf8());
        assert(splitConnSock.waitForReadyRead(3000));
        assert(splitConnSock.readAll().startsWith("HTTP/1.1 101"));
        splitConnSock.close();
    }

    // === Negative 2: Missing & wrong session token -> HTTP/1.1 401 Unauthorized ===
    {
        std::cout << "[Web-P0 T4.3] Negative 2: Missing / wrong token -> 401 Unauthorized...\n";
        QTcpSocket noTokSock;
        QByteArray left;
        const QByteArray hdr1 = performRawHttpUpgrade(
            host, port, QStringLiteral("/"),
            QStringLiteral("http://localhost:5173"),
            QStringLiteral("dGhlIHNhbXBsZSBub25jZQ=="),
            noTokSock, left);
        assert(hdr1.startsWith("HTTP/1.1 401"));
        noTokSock.close();

        QTcpSocket badTokSock;
        const QByteArray hdr2 = performRawHttpUpgrade(
            host, port, QStringLiteral("/?token=00000000000000000000000000000000"),
            QStringLiteral("http://127.0.0.1:5173"),
            QStringLiteral("dGhlIHNhbXBsZSBub25jZQ=="),
            badTokSock, left);
        assert(hdr2.startsWith("HTTP/1.1 401"));
        badTokSock.close();
    }

    // === Negative 3: Unmasked client frame (MASK == 0) -> Close 1002 Protocol Error ===
    {
        std::cout << "[Web-P0 T4.4] Negative 3: Unmasked client frame -> Close 1002...\n";
        QTcpSocket unmaskedSock;
        QByteArray recvBuf;
        const QString key = QStringLiteral("dGhlIHNhbXBsZSBub25jZQ==");
        const QByteArray hdr = performRawHttpUpgrade(
            host, port, QStringLiteral("/?token=") + token,
            QStringLiteral("http://localhost:5173"),
            key, unmaskedSock, recvBuf);
        assert(hdr.startsWith("HTTP/1.1 101"));

        const QByteArray unmaskedPing = encodeMaskedClientFrame(
            0x1U, QByteArrayLiteral("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}"), true, /*masked=*/false);
        unmaskedSock.write(unmaskedPing);
        assert(unmaskedSock.waitForBytesWritten(3000));

        const WsFrame closeFrame = readNextServerFrame(unmaskedSock, recvBuf);
        assert(closeFrame.opcode == 0x8U);
        assert(closeFrame.payload.size() >= 2);
        const std::uint16_t closeCode =
            (static_cast<std::uint16_t>(static_cast<std::uint8_t>(closeFrame.payload[0])) << 8) |
            static_cast<std::uint16_t>(static_cast<std::uint8_t>(closeFrame.payload[1]));
        assert(closeCode == 1002U);
        unmaskedSock.close();
    }

    // === Positive Control 1: Full RFC 6455 101 Handshake with Sec-WebSocket-Accept verification ===
    std::cout << "[Web-P0 T4.5] Positive 1: RFC 6455 101 Switching Protocols + pipelined TCMS/TCEX RPCs...\n";
    QTcpSocket ws;
    QByteArray recvBuf;
    const QString secKey = QStringLiteral("x3JJHMbDL1EzLkh9GBhXDw==");
    const QByteArray expectedAccept = QCryptographicHash::hash(
        secKey.toUtf8() + QByteArrayLiteral("258EAFA5-E914-47DA-95CA-C5AB0DC85B11"),
        QCryptographicHash::Sha1).toBase64();
    const QByteArray upgHdr = performRawHttpUpgrade(
        host, port, QStringLiteral("/?token=") + token,
        QStringLiteral("http://localhost:5173"),
        secKey, ws, recvBuf);
    assert(upgHdr.startsWith("HTTP/1.1 101"));
    assert(upgHdr.contains("Sec-WebSocket-Accept: " + expectedAccept));

    // === Negative 4: Host filesystem path access blocked with ERR_WS_HOST_FS_DISABLED ===
    auto sendRpcAndReadText = [&](const QJsonObject& reqObj) -> QJsonObject {
        const QByteArray rawJson = QJsonDocument(reqObj).toJson(QJsonDocument::Compact);
        ws.write(encodeMaskedClientFrame(0x1U, rawJson, true, true));
        assert(ws.waitForBytesWritten(5000));
        const WsFrame tf = readNextServerFrame(ws, recvBuf);
        assert(tf.opcode == 0x1U);
        return QJsonDocument::fromJson(tf.payload).object();
    };

    {
        std::cout << "[Web-P0 T4.6] Negative 4: projectPath & orthoQuadSheetPngPath -> ERR_WS_HOST_FS_DISABLED...\n";
        const QJsonObject r1 = sendRpcAndReadText(QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), 10},
            {QStringLiteral("method"), QStringLiteral("workspace.load")},
            {QStringLiteral("params"), QJsonObject{{QStringLiteral("projectPath"), QStringLiteral("C:/secret.tcproj")}}}
        });
        assert(r1.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString()
                   .contains(QLatin1String("ERR_WS_HOST_FS_DISABLED")));

        const QJsonObject r2 = sendRpcAndReadText(QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), 11},
            {QStringLiteral("method"), QStringLiteral("workspace.capture_snapshot")},
            {QStringLiteral("params"), QJsonObject{{QStringLiteral("orthoQuadSheetPngPath"), QStringLiteral("C:/out.png")}}}
        });
        assert(r2.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString()
                   .contains(QLatin1String("ERR_WS_HOST_FS_DISABLED")));

        // Negative 4b: Host-FS bypass via ImportedBodyFeature sourceStepPath inside CadTransaction & projectJson!
        Model::CadTransaction sneakTx;
        Model::CreateFeatureOp sneakImp;
        sneakImp.featureId = -201;
        sneakImp.typeId = QStringLiteral("solid.imported_body");
        sneakImp.name = QStringLiteral("SneakHostStep");
        sneakImp.params.setString(QStringLiteral("sourceStepPath"), QStringLiteral("C:/secret_part.step"));
        sneakTx.ops.push_back(sneakImp);

        const QJsonObject r3 = sendRpcAndReadText(QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), 12},
            {QStringLiteral("method"), QStringLiteral("workspace.stage_or_commit")},
            {QStringLiteral("params"), QJsonObject{
                {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
                {QStringLiteral("transaction"), sneakTx.toJson()}
            }}
        });
        assert(r3.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString()
                   .contains(QLatin1String("ERR_WS_HOST_FS_DISABLED")));

        QJsonObject sneakProj = Workspace::CadWorkspaceDocument{}.serializeToJson();
        sneakProj[QStringLiteral("features")] = QJsonArray{
            QJsonObject{
                {QStringLiteral("id"), 1},
                {QStringLiteral("type"), QStringLiteral("ImportedBodyFeature")},
                {QStringLiteral("name"), QStringLiteral("SneakJsonStep")},
                {QStringLiteral("sourceStepPath"), QStringLiteral("C:/secret_part.step")}
            }
        };
        const QJsonObject r4 = sendRpcAndReadText(QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), 13},
            {QStringLiteral("method"), QStringLiteral("workspace.load")},
            {QStringLiteral("params"), QJsonObject{{QStringLiteral("projectJson"), sneakProj}}}
        });
        assert(r4.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString()
                   .contains(QLatin1String("ERR_WS_HOST_FS_DISABLED")));

        // Negative 4c: Second-order .tcproj v3 canonicalParams.sourceStepPath bypass (empty fo.sourceStepPath)!
        Model::ParamBag sneakBag;
        sneakBag.setString(QStringLiteral("sourceStepPath"), QStringLiteral("C:/secret_part.step"));
        QJsonObject sneakV3 = Workspace::CadWorkspaceDocument{}.serializeToJson(3);
        sneakV3[QStringLiteral("features")] = QJsonArray{
            QJsonObject{
                {QStringLiteral("id"), 1},
                {QStringLiteral("type"), QStringLiteral("ImportedBodyFeature")},
                {QStringLiteral("canonicalTypeId"), QStringLiteral("solid.imported_body")},
                {QStringLiteral("name"), QStringLiteral("SneakV3Step")},
                {QStringLiteral("sourceStepPath"), QString()},
                {QStringLiteral("canonicalParams"), sneakBag.toJson()}
            }
        };
        const QJsonObject r5 = sendRpcAndReadText(QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), 14},
            {QStringLiteral("method"), QStringLiteral("workspace.load")},
            {QStringLiteral("params"), QJsonObject{{QStringLiteral("projectJson"), sneakV3}}}
        });
        assert(r5.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString()
                   .contains(QLatin1String("ERR_WS_HOST_FS_DISABLED")));
    }

    // === Positive Control 2: Pipelined Masked Requests (stage_or_commit w/ returnSceneTcms + export_step_bytes) ===
    const QJsonObject reqStage{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 101},
        {QStringLiteral("method"), QStringLiteral("workspace.stage_or_commit")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
            {QStringLiteral("returnSceneTcms"), true},
            {QStringLiteral("transaction"), buildBracketAndNotchedTubeTxJson()}
        }}
    };
    const QJsonObject reqStep{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 102},
        {QStringLiteral("method"), QStringLiteral("workspace.export_step_bytes")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("includeTubeMembers"), true},
            {QStringLiteral("encoding"), QStringLiteral("binary")}
        }}
    };

    // Write BOTH masked frames back-to-back in a single pipelined TCP burst!
    QByteArray pipelinedBurst;
    pipelinedBurst.append(encodeMaskedClientFrame(0x1U, QJsonDocument(reqStage).toJson(QJsonDocument::Compact)));
    pipelinedBurst.append(encodeMaskedClientFrame(0x1U, QJsonDocument(reqStep).toJson(QJsonDocument::Compact)));
    ws.write(pipelinedBurst);
    assert(ws.waitForBytesWritten(5000));

    std::map<std::uint64_t, QByteArray> pendingBinByReqId;
    std::map<std::uint64_t, QJsonObject> jsonByReqId;
    while (jsonByReqId.size() < 2ULL) {
        const WsFrame f = readNextServerFrame(ws, recvBuf);
        if (f.opcode == 0x2U) {
            assert(f.payload.size() >= 16);
            if (std::memcmp(f.payload.constData(), "TCMS", 4) == 0) {
                Workspace::TcmsHeaderV1 th{};
                std::memcpy(&th, f.payload.constData(), sizeof(th));
                pendingBinByReqId[th.rpcRequestId] = f.payload;
            } else if (std::memcmp(f.payload.constData(), "TCEX", 4) == 0) {
                Workspace::TcexHeaderV1 eh{};
                std::memcpy(&eh, f.payload.constData(), sizeof(eh));
                assert(eh.version == 1U && eh.formatEnum == 1U);
                pendingBinByReqId[eh.rpcRequestId] = f.payload;
            } else {
                assert(false && "Unexpected binary FourCC");
            }
        } else if (f.opcode == 0x1U) {
            const QJsonObject jo = QJsonDocument::fromJson(f.payload).object();
            if (jo.contains(QStringLiteral("error"))) {
                std::cerr << "Unexpected RPC error: " << f.payload.toStdString() << "\n";
                assert(false && "Unexpected RPC error in pipelined burst");
            }
            const auto id = static_cast<std::uint64_t>(jo.value(QStringLiteral("id")).toInteger(0));
            // Verify Binary-Before-Text ordering: binary attachment MUST already be in pendingBinByReqId!
            assert(pendingBinByReqId.count(id) == 1ULL);
            jsonByReqId[id] = jo;
        }
    }

    const QJsonObject stageRes = jsonByReqId.at(101ULL).value(QStringLiteral("result")).toObject();
    assert(stageRes.value(QStringLiteral("committed")).toBool());
    assert(stageRes.value(QStringLiteral("hasBinaryAttachment")).toBool());
    const double rTotal = stageRes.value(QStringLiteral("verifyReport")).toObject().value(QStringLiteral("rewardTotal")).toDouble(-10.0);
    assert(std::abs(rTotal - 10.0) <= 1e-6);
    assert(Workspace::TcmsPacketInspector::validatePacket(pendingBinByReqId.at(101ULL)));

    const QJsonObject stepRes = jsonByReqId.at(102ULL).value(QStringLiteral("result")).toObject();
    assert(stepRes.value(QStringLiteral("ok")).toBool());
    assert(stepRes.value(QStringLiteral("exportedBodyCount")).toInt() == 3); // B1 + T1 + T2!
    const QByteArray stepRaw = pendingBinByReqId.at(102ULL).mid(sizeof(Workspace::TcexHeaderV1));
    assert(stepRaw.contains("ISO-10303-21;"));
    assert(stepRaw.contains("END-ISO-10303-21;"));

    // === Positive Control 3: Zero-Disk Round-Trip (serialize/load, DXF, YBC, Ortho PNG, TCSB, Fragmentation, Ping/Pong) ===
    std::cout << "[Web-P0 T4.7] Positive 3: serialize/load hash match, DXF TCEX, YBC DEC-SC-004, Ortho PNG, TCSB, FIN=0, Ping...\n";

    // 3a. workspace.export_dxf_bytes (TCEX v1 format=2)
    ws.write(encodeMaskedClientFrame(0x1U, QJsonDocument(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 103},
        {QStringLiteral("method"), QStringLiteral("workspace.export_dxf_bytes")},
        {QStringLiteral("params"), QJsonObject{}}
    }).toJson(QJsonDocument::Compact)));
    assert(ws.waitForBytesWritten(5000));
    const auto [dxfBin, dxfTxt] = readBinaryThenTextPair(ws, recvBuf);
    Workspace::TcexHeaderV1 dxfHdr{};
    std::memcpy(&dxfHdr, dxfBin.payload.constData(), sizeof(dxfHdr));
    assert(std::memcmp(dxfHdr.magic, "TCEX", 4) == 0 && dxfHdr.formatEnum == 2U && dxfHdr.rpcRequestId == 103ULL);
    assert(dxfBin.payload.mid(sizeof(dxfHdr)).contains("AC1009"));

    // 3b. workspace.export_ybc_json (T1 has YBC rows, T2 is empty per DEC-SC-004!)
    const QJsonObject ybcResp = sendRpcAndReadText(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 104},
        {QStringLiteral("method"), QStringLiteral("workspace.export_ybc_json")},
        {QStringLiteral("params"), QJsonObject{}}
    });
    const QJsonArray ybcMembers = ybcResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("members")).toArray();
    assert(ybcMembers.size() == 2);
    assert(!ybcMembers[0].toObject().value(QStringLiteral("ybcTable")).toArray().isEmpty());
    assert(ybcMembers[1].toObject().value(QStringLiteral("ybcTable")).toArray().isEmpty());

    // 3c. workspace.capture_snapshot(includeOrthoQuadPngBase64: true) -> valid 1024x1024 PNG signature in RAM
    const QJsonObject snapResp = sendRpcAndReadText(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 105},
        {QStringLiteral("method"), QStringLiteral("workspace.capture_snapshot")},
        {QStringLiteral("params"), QJsonObject{{QStringLiteral("includeOrthoQuadPngBase64"), true}}}
    });
    const QJsonObject visObj = snapResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("visualSensors")).toObject();
    const QByteArray pngBytes = QByteArray::fromBase64(visObj.value(QStringLiteral("orthoQuadSheetPngBase64")).toString().toLatin1());
    assert(pngBytes.size() > 256);
    const std::uint8_t pngSig[8] = {0x89U, 'P', 'N', 'G', 0x0DU, 0x0AU, 0x1AU, 0x0AU};
    assert(std::memcmp(pngBytes.constData(), pngSig, 8) == 0);
    // PNG IHDR big-endian width (bytes 16..19) & height (bytes 20..23) == 1024 x 1024
    const auto* pb = reinterpret_cast<const std::uint8_t*>(pngBytes.constData());
    const std::uint32_t pngW = (std::uint32_t(pb[16]) << 24) | (std::uint32_t(pb[17]) << 16) | (std::uint32_t(pb[18]) << 8) | pb[19];
    const std::uint32_t pngH = (std::uint32_t(pb[20]) << 24) | (std::uint32_t(pb[21]) << 16) | (std::uint32_t(pb[22]) << 8) | pb[23];
    assert(pngW == 1024U && pngH == 1024U);

    // 3d. Fragmented WebSocket message (FIN=0 Text + interleaved Ping 0x9 + FIN=1 Continuation 0x0) for workspace.serialize!
    const QByteArray serJson = QJsonDocument(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 106},
        {QStringLiteral("method"), QStringLiteral("workspace.serialize")},
        {QStringLiteral("params"), QJsonObject{{QStringLiteral("schemaVersion"), 3}}}
    }).toJson(QJsonDocument::Compact);
    const qsizetype half = serJson.size() / 2;
    ws.write(encodeMaskedClientFrame(0x1U, serJson.left(half), /*fin=*/false));
    ws.write(encodeMaskedClientFrame(0x9U, QByteArrayLiteral("heartbeat-42"), /*fin=*/true)); // Ping mid-fragment!
    ws.write(encodeMaskedClientFrame(0x0U, serJson.mid(half), /*fin=*/true));
    assert(ws.waitForBytesWritten(5000));

    const WsFrame pongFrame = readNextServerFrame(ws, recvBuf);
    assert(pongFrame.opcode == 0xAU && pongFrame.payload == QByteArrayLiteral("heartbeat-42"));
    const WsFrame serFrame = readNextServerFrame(ws, recvBuf);
    assert(serFrame.opcode == 0x1U);
    const QJsonObject serRes = QJsonDocument::fromJson(serFrame.payload).object().value(QStringLiteral("result")).toObject();
    const QString savedHash = serRes.value(QStringLiteral("stateHash")).toString();
    const QJsonObject savedProj = serRes.value(QStringLiteral("projectJson")).toObject();
    assert(!savedHash.isEmpty() && !savedProj.isEmpty());

    const QJsonObject reloadRes = sendRpcAndReadText(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 107},
        {QStringLiteral("method"), QStringLiteral("workspace.load")},
        {QStringLiteral("params"), QJsonObject{{QStringLiteral("projectJson"), savedProj}}}
    }).value(QStringLiteral("result")).toObject();
    assert(reloadRes.value(QStringLiteral("stateHash")).toString() == savedHash);

    // 3e. Binary STL streaming via 24-byte TCSB v1 frames + scan.stream_finish returning SLOD TCMS v1!
    const std::vector<uint8_t> stlBytes = buildMiniBinaryStl(16U);
    const QJsonObject begRes = sendRpcAndReadText(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 108},
        {QStringLiteral("method"), QStringLiteral("scan.stream_begin")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("totalFileBytes"), static_cast<qint64>(stlBytes.size())},
            {QStringLiteral("fileName"), QStringLiteral("browser_scan.stl")}
        }}
    }).value(QStringLiteral("result")).toObject();
    const auto streamId = static_cast<std::uint32_t>(begRes.value(QStringLiteral("streamId")).toInt(0));
    assert(streamId > 0U);

    const size_t splitAt = 131ULL;
    for (int ci = 0; ci < 2; ++ci) {
        const size_t off = (ci == 0) ? 0ULL : splitAt;
        const size_t len = (ci == 0) ? splitAt : (stlBytes.size() - splitAt);
        Workspace::TcsbHeaderV1 tcsb{};
        tcsb.streamId = streamId;
        tcsb.rpcRequestId = 5000ULL + static_cast<std::uint64_t>(ci);
        tcsb.chunkIndex = static_cast<std::uint64_t>(ci);
        QByteArray binChunk(reinterpret_cast<const char*>(&tcsb), sizeof(tcsb));
        binChunk.append(reinterpret_cast<const char*>(stlBytes.data() + off), static_cast<qsizetype>(len));

        ws.write(encodeMaskedClientFrame(0x2U, binChunk));
        assert(ws.waitForBytesWritten(5000));
        const WsFrame ackF = readNextServerFrame(ws, recvBuf);
        assert(ackF.opcode == 0x1U);
        const QJsonObject ackJson = QJsonDocument::fromJson(ackF.payload).object();
        assert(static_cast<std::uint64_t>(ackJson.value(QStringLiteral("id")).toInteger(0)) == tcsb.rpcRequestId);
    }

    ws.write(encodeMaskedClientFrame(0x1U, QJsonDocument(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 109},
        {QStringLiteral("method"), QStringLiteral("scan.stream_finish")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("streamId"), static_cast<int>(streamId)},
            {QStringLiteral("buildBvh"), true},
            {QStringLiteral("returnStlLodTcms"), true}
        }}
    }).toJson(QJsonDocument::Compact)));
    assert(ws.waitForBytesWritten(5000));
    const auto [slodBin, slodTxt] = readBinaryThenTextPair(ws, recvBuf);
    assert(Workspace::TcmsPacketInspector::validatePacket(slodBin.payload));
    const QJsonObject finObj = QJsonDocument::fromJson(slodTxt.payload).object().value(QStringLiteral("result")).toObject();
    assert(finObj.value(QStringLiteral("triangleCount")).toInt() == 16);
    assert(finObj.value(QStringLiteral("vertexReallocCount")).toInt() == 0);

    // 3f. Clean shutdown via sandbox.shutdown (0 orphan processes)
    const QJsonObject shutResp = sendRpcAndReadText(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 999},
        {QStringLiteral("method"), QStringLiteral("sandbox.shutdown")},
        {QStringLiteral("params"), QJsonObject{}}
    });
    assert(shutResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("shutdown")).toBool());
    ws.close();
    assert(worker.waitForFinished(5000));
    assert(worker.exitStatus() == QProcess::NormalExit && worker.exitCode() == 0);
}

void testWorkspaceRootUnicodeTrailingSlashAndUndoGhostReset()
{
    std::cout << "[Web-P0 T4.8] --workspace-root Unicode Vietnamese + trailing slash + '..' escape + Undo Ghost reset...\n";
    QTemporaryDir outerTmp;
    assert(outerTmp.isValid());
    const QString rootWithViAndSlash = QDir(outerTmp.path()).filePath(QStringLiteral("Thư mục Gá Hàn 2026")) + QLatin1Char('/');
    assert(QDir().mkpath(rootWithViAndSlash));

    Workspace::CadWorkspaceDocument sampleWs;
    const QString insidePath = QDir(rootWithViAndSlash).filePath(QStringLiteral("bản vẽ hợp lệ.tcproj"));
    const QString outsidePath = QDir(outerTmp.path()).filePath(QStringLiteral("outside_secret.tcproj"));
    assert(sampleWs.saveToFile(insidePath));
    assert(sampleWs.saveToFile(outsidePath));

    QProcess worker;
    worker.setProcessChannelMode(QProcess::SeparateChannels);
    worker.start(QStringLiteral(TUBECAD_WORKER_EXE),
                 QStringList{
                     QStringLiteral("--mode=web-ws"),
                     QStringLiteral("--port=0"),
                     QStringLiteral("--workspace-root=%1").arg(rootWithViAndSlash),
                     QStringLiteral("--parent-pid=%1").arg(QCoreApplication::applicationPid())
                 });
    assert(worker.waitForStarted(5000));

    QByteArray stdoutBuf;
    QElapsedTimer bootTimer;
    bootTimer.start();
    while (!stdoutBuf.contains('\n')) {
        assert(bootTimer.elapsed() < 8000);
        if (worker.bytesAvailable() == 0) worker.waitForReadyRead(200);
        stdoutBuf.append(worker.readAllStandardOutput());
    }
    const QJsonObject listenInfo = QJsonDocument::fromJson(stdoutBuf.left(stdoutBuf.indexOf('\n')).trimmed()).object();
    const QString host = listenInfo.value(QStringLiteral("host")).toString();
    const quint16 port = static_cast<quint16>(listenInfo.value(QStringLiteral("port")).toInt(0));
    const QString token = listenInfo.value(QStringLiteral("token")).toString();

    // Illegal 1-byte Close frame -> Close 1002 Protocol Error (RFC 6455 §5.5.1)
    {
        QTcpSocket badCloseSock;
        QByteArray rbuf;
        const QByteArray hdr = performRawHttpUpgrade(
            host, port, QStringLiteral("/?token=") + token,
            QStringLiteral("http://localhost:5173"),
            QStringLiteral("dGhlIHNhbXBsZSBub25jZQ=="), badCloseSock, rbuf);
        assert(hdr.startsWith("HTTP/1.1 101"));
        badCloseSock.write(encodeMaskedClientFrame(0x8U, QByteArray(1, 'X'), true, true));
        assert(badCloseSock.waitForBytesWritten(3000));
        const WsFrame cf = readNextServerFrame(badCloseSock, rbuf);
        assert(cf.opcode == 0x8U && cf.payload.size() >= 2);
        const std::uint16_t cc = (std::uint16_t(std::uint8_t(cf.payload[0])) << 8) | std::uint8_t(cf.payload[1]);
        assert(cc == 1002U);
        badCloseSock.close();
    }

    QTcpSocket ws;
    QByteArray recvBuf;
    const QByteArray hdr = performRawHttpUpgrade(
        host, port, QStringLiteral("/?token=") + token,
        QStringLiteral("http://localhost:5173"),
        QStringLiteral("dGhlIHNhbXBsZSBub25jZQ=="), ws, recvBuf);
    assert(hdr.startsWith("HTTP/1.1 101"));

    auto sendRpc = [&](const QJsonObject& reqObj) -> QJsonObject {
        ws.write(encodeMaskedClientFrame(0x1U, QJsonDocument(reqObj).toJson(QJsonDocument::Compact)));
        assert(ws.waitForBytesWritten(5000));
        const WsFrame tf = readNextServerFrame(ws, recvBuf);
        assert(tf.opcode == 0x1U);
        return QJsonDocument::fromJson(tf.payload).object();
    };

    // Valid relative file inside Vietnamese + trailing-slash --workspace-root MUST succeed!
    const QJsonObject okLoad = sendRpc(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 201},
        {QStringLiteral("method"), QStringLiteral("workspace.load")},
        {QStringLiteral("params"), QJsonObject{{QStringLiteral("projectPath"), QStringLiteral("bản vẽ hợp lệ.tcproj")}}}
    });
    assert(okLoad.value(QStringLiteral("result")).toObject().value(QStringLiteral("loaded")).toBool());

    // '..' traversal escaping --workspace-root MUST be blocked with ERR_WS_HOST_FS_DISABLED!
    const QJsonObject badTraversal = sendRpc(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 202},
        {QStringLiteral("method"), QStringLiteral("workspace.load")},
        {QStringLiteral("params"), QJsonObject{{QStringLiteral("projectPath"), QStringLiteral("../outside_secret.tcproj")}}}
    });
    assert(badTraversal.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString()
               .contains(QLatin1String("ERR_WS_HOST_FS_DISABLED")));

    // Commit tx -> Stage GhostPreview -> Undo with returnSceneTcms:true MUST clear stale GPRE!
    const QJsonObject cResp = sendRpc(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 203},
        {QStringLiteral("method"), QStringLiteral("workspace.stage_or_commit")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
            {QStringLiteral("transaction"), buildBracketAndNotchedTubeTxJson()}
        }}
    });
    assert(cResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("committed")).toBool());

    Model::CadTransaction ghostTx;
    Model::WorkspaceDomainOp extraTube;
    extraTube.domainTypeId = QStringLiteral("tube.cut_weld_member");
    extraTube.name = QStringLiteral("StaleGhostStrut");
    extraTube.params.setVec3(QStringLiteral("startPoint"), Eigen::Vector3d(0.0, 0.0, 100.0));
    extraTube.params.setVec3(QStringLiteral("endPoint"), Eigen::Vector3d(200.0, 0.0, 100.0));
    ghostTx.ops.push_back(extraTube);

    const QJsonObject gResp = sendRpc(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 204},
        {QStringLiteral("method"), QStringLiteral("workspace.stage_or_commit")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("stageMode"), QStringLiteral("GhostPreview")},
            {QStringLiteral("transaction"), ghostTx.toJson()}
        }}
    });
    assert(gResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("staged")).toBool());

    ws.write(encodeMaskedClientFrame(0x1U, QJsonDocument(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 205},
        {QStringLiteral("method"), QStringLiteral("workspace.undo")},
        {QStringLiteral("params"), QJsonObject{{QStringLiteral("returnSceneTcms"), true}}}
    }).toJson(QJsonDocument::Compact)));
    assert(ws.waitForBytesWritten(5000));
    const auto [undoBin, undoTxt] = readBinaryThenTextPair(ws, recvBuf);
    (void)undoTxt;
    Workspace::TcmsHeaderV1 undoHdr{};
    std::memcpy(&undoHdr, undoBin.payload.constData(), sizeof(undoHdr));
    assert((undoHdr.flags & Workspace::TcmsFlags::HasGhost) == 0U);

    sendRpc(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 206},
        {QStringLiteral("method"), QStringLiteral("sandbox.shutdown")},
        {QStringLiteral("params"), QJsonObject{}}
    });
    ws.close();
    assert(worker.waitForFinished(5000));
    assert(worker.exitCode() == 0);
}

} // namespace

int main(int argc, char** argv)
{
    std::cout.setf(std::ios::unitbuf);
    QCoreApplication app(argc, argv);
    testCliNonLoopbackGuardNegative();
    testEndToEndWebSocketWorkerAndSecurityNegatives();
    testWorkspaceRootUnicodeTrailingSlashAndUndoGhostReset();
    std::cout << "All WebP0WebSocketWorkerTest assertions PASSED!\n";
    return 0;
}
