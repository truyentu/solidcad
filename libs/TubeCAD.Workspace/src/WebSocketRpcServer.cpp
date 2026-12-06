// libs/TubeCAD.Workspace/src/WebSocketRpcServer.cpp
// Layer 2 Lightweight & Secure RFC 6455 WebSocket JSON-RPC + Binary Frame Server over Qt6::Network (ZERO VTK/QtGui).

#include <TubeCAD/Workspace/WebSocketRpcServer.h>

#ifndef __EMSCRIPTEN__

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>
#include <cstring>

namespace TubeCAD::Workspace {

namespace {

constexpr qsizetype kMaxHttpHeaderBytes = 16 * 1024;             // 16 KiB
constexpr std::uint64_t kMaxWsMessageBytes = 64ULL * 1024ULL * 1024ULL; // 64 MiB
constexpr int kRpcParseError = -32700;

bool resolveBindAddress(const QString& hostStr, QHostAddress& outAddr, bool& outIsLoopback)
{
    const QString h = hostStr.trimmed();
    if (h.isEmpty() || h == QLatin1String("127.0.0.1") || h.compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0) {
        outAddr = QHostAddress::LocalHost; outIsLoopback = true; return true;
    }
    if (h == QLatin1String("::1") || h == QLatin1String("[::1]")) {
        outAddr = QHostAddress::LocalHostIPv6; outIsLoopback = true; return true;
    }
    if (h == QLatin1String("0.0.0.0")) {
        outAddr = QHostAddress::AnyIPv4; outIsLoopback = false; return true;
    }
    if (h == QLatin1String("::")) {
        outAddr = QHostAddress::AnyIPv6; outIsLoopback = false; return true;
    }
    QHostAddress parsed;
    if (!parsed.setAddress(h)) return false;
    outAddr = parsed;
    outIsLoopback = parsed.isLoopback();
    return true;
}

QString generateRandomHexToken32()
{
    return QStringLiteral("%1%2")
        .arg(QRandomGenerator::system()->generate64(), 16, 16, QLatin1Char('0'))
        .arg(QRandomGenerator::system()->generate64(), 16, 16, QLatin1Char('0'));
}

} // namespace

WebSocketRpcServer::WebSocketRpcServer(SandboxRpcServer* rpcServer, QObject* parent)
    : QObject(parent), m_rpcServer(rpcServer), m_tcpServer(new QTcpServer(this))
{
    connect(m_tcpServer, &QTcpServer::newConnection, this, &WebSocketRpcServer::onNewConnection);
}

WebSocketRpcServer::~WebSocketRpcServer() { stop(); }

bool WebSocketRpcServer::constantTimeEquals(const QByteArray& a, const QByteArray& b) noexcept
{
    const qsizetype maxLen = std::max(a.size(), b.size());
    unsigned char diff = (a.size() == b.size()) ? 0U : 1U;
    for (qsizetype i = 0; i < maxLen; ++i) {
        const unsigned char ca = (i < a.size()) ? static_cast<unsigned char>(a[i]) : 0U;
        const unsigned char cb = (i < b.size()) ? static_cast<unsigned char>(b[i]) : 0U;
        diff |= static_cast<unsigned char>(ca ^ cb);
    }
    return diff == 0U && !a.isEmpty();
}

bool WebSocketRpcServer::start(const WebSocketServerOptions& opts, QString* outError)
{
    stop();
    if (!m_rpcServer) {
        if (outError) *outError = QStringLiteral("SandboxRpcServer pointer is null.");
        return false;
    }

    QHostAddress bindAddr;
    bool isLoopback = false;
    if (!resolveBindAddress(opts.host, bindAddr, isLoopback)) {
        if (outError) *outError = QStringLiteral("Invalid --host address: '%1'.").arg(opts.host);
        return false;
    }

    // Security Gate 1: Non-loopback binding requires explicit --allow-lan AND explicit >= 16-char --token
    if (!isLoopback) {
        if (!opts.allowLan || opts.allowUnauthenticatedLocal || opts.sessionToken.trimmed().size() < 16) {
            if (outError) {
                *outError = QStringLiteral(
                    "Refusing non-loopback host '%1' without both --allow-lan and explicit --token (>= 16 chars).")
                    .arg(opts.host);
            }
            return false;
        }
    }

    m_opts = opts;
    if (m_opts.allowUnauthenticatedLocal) {
        m_sessionToken.clear();
    } else if (!m_opts.sessionToken.trimmed().isEmpty()) {
        m_sessionToken = m_opts.sessionToken.trimmed();
    } else {
        m_sessionToken = generateRandomHexToken32();
    }

    // Security Gate 4: Host filesystem sandbox enabled by default in web-ws mode
    m_rpcServer->setHostFilesystemRestricted(true, m_opts.allowedWorkspaceRoot);

    if (!m_tcpServer->listen(bindAddr, m_opts.port)) {
        if (outError) *outError = m_tcpServer->errorString();
        return false;
    }

    m_boundHost = bindAddr.toString();
    m_boundPort = m_tcpServer->serverPort();
    return true;
}

void WebSocketRpcServer::stop()
{
    if (m_tcpServer && m_tcpServer->isListening()) m_tcpServer->close();
    for (auto& s : m_sessions) {
        if (s && s->socket) {
            s->socket->disconnect(this);
            s->socket->close();
            s->socket->deleteLater();
            s->socket = nullptr;
        }
    }
    m_sessions.clear();
    m_boundPort = 0;
}

bool WebSocketRpcServer::isListening() const noexcept { return m_tcpServer && m_tcpServer->isListening(); }

QString WebSocketRpcServer::wsUrl() const
{
    const QString hostPart = m_boundHost.contains(QLatin1Char(':')) ? QStringLiteral("[%1]").arg(m_boundHost) : m_boundHost;
    return m_sessionToken.isEmpty()
        ? QStringLiteral("ws://%1:%2/").arg(hostPart).arg(m_boundPort)
        : QStringLiteral("ws://%1:%2/?token=%3").arg(hostPart).arg(m_boundPort).arg(m_sessionToken);
}

void WebSocketRpcServer::onNewConnection()
{
    m_sessions.erase(
        std::remove_if(m_sessions.begin(), m_sessions.end(),
                       [](const std::unique_ptr<ClientSession>& s) { return !s || s->socket == nullptr; }),
        m_sessions.end());

    while (m_tcpServer->hasPendingConnections()) {
        QTcpSocket* sock = m_tcpServer->nextPendingConnection();
        if (!sock) continue;
        sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);

        auto sess = std::make_unique<ClientSession>();
        sess->socket = sock;
        m_sessions.push_back(std::move(sess));

        connect(sock, &QTcpSocket::readyRead, this, [this, sock]() { onClientReadyRead(sock); });
        connect(sock, &QTcpSocket::disconnected, this, [this, sock]() { onClientDisconnected(sock); });

        if (sock->bytesAvailable() > 0) {
            onClientReadyRead(sock);
        }
    }
}

WebSocketRpcServer::ClientSession* WebSocketRpcServer::findSession(QTcpSocket* sock) noexcept
{
    for (auto& s : m_sessions) {
        if (s && s->socket == sock) return s.get();
    }
    return nullptr;
}

void WebSocketRpcServer::onClientDisconnected(QTcpSocket* sock)
{
    if (ClientSession* s = findSession(sock)) {
        s->closing = true;
        s->socket = nullptr;
        s->recvBuf.clear();
        s->fragPayload.clear();
    }
    if (sock) {
        sock->deleteLater();
    }
}

void WebSocketRpcServer::onClientReadyRead(QTcpSocket* sock)
{
    ClientSession* sess = findSession(sock);
    if (!sess || !sess->socket || sess->closing) return;

    sess->recvBuf.append(sock->readAll());
    if (!sess->upgraded) {
        if (!processHttpHandshake(*sess)) {
            return;
        }
    }
    if (sess->upgraded && !sess->closing && !sess->recvBuf.isEmpty()) {
        processWebSocketFrames(*sess);
    }
}

bool WebSocketRpcServer::isOriginAllowed(const QString& origin) const
{
    const QString trimmed = origin.trimmed();
    if (trimmed.isEmpty()) return true; // Native CLI / C++ client without browser Origin
    for (const QString& allowed : m_opts.allowedOrigins) {
        if (!allowed.trimmed().isEmpty() && trimmed.compare(allowed.trimmed(), Qt::CaseInsensitive) == 0) return true;
    }
    const QUrl url(trimmed, QUrl::StrictMode);
    if (!url.isValid() || !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment()) return false;
    const QString scheme = url.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https")) return false;
    if (!url.path().isEmpty() && url.path() != QLatin1String("/")) return false;
    const QString host = url.host().toLower();
    return host == QLatin1String("127.0.0.1") || host == QLatin1String("localhost") ||
           host == QLatin1String("::1") || host == QLatin1String("[::1]");
}

bool WebSocketRpcServer::isTokenAuthorized(const QString& requestTarget, const QString& authHeader) const
{
    if (m_opts.allowUnauthenticatedLocal) return true;
    const QByteArray expected = m_sessionToken.toUtf8();
    if (expected.isEmpty()) return false;

    QString candidate;
    const QUrl reqUrl(QStringLiteral("http://localhost") + requestTarget);
    if (reqUrl.isValid()) candidate = QUrlQuery(reqUrl).queryItemValue(QStringLiteral("token"), QUrl::FullyDecoded);
    if (candidate.isEmpty()) {
        const QString ah = authHeader.trimmed();
        if (ah.startsWith(QLatin1String("Bearer "), Qt::CaseInsensitive)) candidate = ah.mid(7).trimmed();
    }
    return constantTimeEquals(candidate.toUtf8(), expected);
}

void WebSocketRpcServer::sendRawHttpReject(QTcpSocket* sock, int statusCode, const char* statusText)
{
    if (!sock) return;
    const QByteArray resp = "HTTP/1.1 " + QByteArray::number(statusCode) + " " + statusText +
                            "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    sock->write(resp);
    sock->flush();
    sock->disconnectFromHost();
}

bool WebSocketRpcServer::processHttpHandshake(ClientSession& sess)
{
    const qsizetype hdrEnd = sess.recvBuf.indexOf("\r\n\r\n");
    if (hdrEnd < 0) {
        if (sess.recvBuf.size() > kMaxHttpHeaderBytes) {
            sess.closing = true;
            sendRawHttpReject(sess.socket, 431, "Request Header Fields Too Large");
        }
        return false;
    }

    const QByteArray rawHdrBlock = sess.recvBuf.left(hdrEnd);
    sess.recvBuf.remove(0, hdrEnd + 4);

    const QList<QByteArray> lines = rawHdrBlock.split('\n');
    if (lines.isEmpty()) {
        sess.closing = true;
        sendRawHttpReject(sess.socket, 400, "Bad Request");
        return false;
    }

    const QList<QByteArray> reqParts = lines[0].trimmed().split(' ');
    if (reqParts.size() < 2 || reqParts[0] != "GET" || !reqParts[1].startsWith('/')) {
        sess.closing = true;
        sendRawHttpReject(sess.socket, 400, "Bad Request");
        return false;
    }
    const QString requestTarget = QString::fromUtf8(reqParts[1]);

    QString upgradeVal, connVal, wsKey, wsVer, originVal, authVal;
    int originCount = 0;
    for (qsizetype i = 1; i < lines.size(); ++i) {
        const QByteArray ln = lines[i].trimmed();
        const qsizetype colon = ln.indexOf(':');
        if (colon <= 0) continue;
        const QByteArray k = ln.left(colon).trimmed().toLower();
        const QString v = QString::fromUtf8(ln.mid(colon + 1).trimmed());
        if (k == "upgrade") upgradeVal = upgradeVal.isEmpty() ? v : (upgradeVal + QLatin1String(", ") + v);
        else if (k == "connection") connVal = connVal.isEmpty() ? v : (connVal + QLatin1String(", ") + v);
        else if (k == "sec-websocket-key") wsKey = v;
        else if (k == "sec-websocket-version") wsVer = v;
        else if (k == "origin") { ++originCount; originVal = v; }
        else if (k == "authorization") authVal = v;
    }

    // Security Gate 2: CSWSH Origin check FIRST (reject duplicate Origin headers too) -> 403 Forbidden
    if (originCount > 1 || !isOriginAllowed(originVal)) {
        sess.closing = true;
        sendRawHttpReject(sess.socket, 403, "Forbidden");
        return false;
    }

    // Security Gate 3: Constant-time Session Token check SECOND -> 401 Unauthorized
    if (!isTokenAuthorized(requestTarget, authVal)) {
        sess.closing = true;
        sendRawHttpReject(sess.socket, 401, "Unauthorized");
        return false;
    }

    if (!upgradeVal.contains(QLatin1String("websocket"), Qt::CaseInsensitive) ||
        !connVal.contains(QLatin1String("upgrade"), Qt::CaseInsensitive) ||
        wsVer.trimmed() != QLatin1String("13") ||
        wsKey.trimmed().isEmpty()) {
        sess.closing = true;
        sendRawHttpReject(sess.socket, 400, "Bad Request");
        return false;
    }

    const QByteArray acceptKey = QCryptographicHash::hash(
        wsKey.trimmed().toUtf8() + QByteArrayLiteral("258EAFA5-E914-47DA-95CA-C5AB0DC85B11"),
        QCryptographicHash::Sha1).toBase64();

    const QByteArray resp =
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: " + acceptKey + "\r\n\r\n";
    sess.socket->write(resp);
    sess.socket->flush();
    sess.upgraded = true;
    return true;
}

void WebSocketRpcServer::sendWsFrame(QTcpSocket* sock, std::uint8_t opcode, const QByteArray& payload, bool fin)
{
    if (!sock) return;
    QByteArray hdr;
    hdr.reserve(10);
    hdr.append(static_cast<char>((fin ? 0x80U : 0x00U) | (opcode & 0x0FU)));
    const std::uint64_t len = static_cast<std::uint64_t>(payload.size());
    // Server -> Client frames MUST have MASK == 0 (RFC 6455 §5.1)
    if (len <= 125ULL) {
        hdr.append(static_cast<char>(len));
    } else if (len <= 65535ULL) {
        hdr.append(static_cast<char>(126U));
        hdr.append(static_cast<char>((len >> 8) & 0xFFU));
        hdr.append(static_cast<char>(len & 0xFFU));
    } else {
        hdr.append(static_cast<char>(127U));
        for (int shift = 56; shift >= 0; shift -= 8) {
            hdr.append(static_cast<char>((len >> shift) & 0xFFU));
        }
    }
    sock->write(hdr);
    if (!payload.isEmpty()) {
        sock->write(payload);
    }
}

void WebSocketRpcServer::sendWsCloseAndDisconnect(ClientSession& sess, std::uint16_t closeCode)
{
    if (sess.closing || !sess.socket) return;
    sess.closing = true;
    QByteArray body(2, '\0');
    body[0] = static_cast<char>((closeCode >> 8) & 0xFFU);
    body[1] = static_cast<char>(closeCode & 0xFFU);
    sendWsFrame(sess.socket, 0x8U, body, true);
    sess.socket->flush();
    sess.socket->disconnectFromHost();
}

void WebSocketRpcServer::processWebSocketFrames(ClientSession& sess)
{
    while (!sess.closing && sess.socket && sess.recvBuf.size() >= 2) {
        const auto* b = reinterpret_cast<const std::uint8_t*>(sess.recvBuf.constData());
        const bool fin = (b[0] & 0x80U) != 0U;
        const std::uint8_t rsv = b[0] & 0x70U;
        const std::uint8_t opcode = b[0] & 0x0FU;
        const bool masked = (b[1] & 0x80U) != 0U;
        const std::uint8_t len7 = b[1] & 0x7FU;

        if (rsv != 0U || !masked) {
            // RFC 6455 §5.1: Unmasked client frame or non-zero RSV -> Close 1002 Protocol Error
            sendWsCloseAndDisconnect(sess, 1002U);
            return;
        }

        std::uint64_t payloadLen = len7;
        qsizetype hdrLen = 2;
        if (len7 == 126U) {
            if (sess.recvBuf.size() < 4) return;
            payloadLen = (static_cast<std::uint64_t>(b[2]) << 8) | static_cast<std::uint64_t>(b[3]);
            if (payloadLen < 126ULL) { sendWsCloseAndDisconnect(sess, 1002U); return; }
            hdrLen = 4;
        } else if (len7 == 127U) {
            if (sess.recvBuf.size() < 10) return;
            if ((b[2] & 0x80U) != 0U) { sendWsCloseAndDisconnect(sess, 1002U); return; }
            payloadLen = 0ULL;
            for (int i = 2; i < 10; ++i) payloadLen = (payloadLen << 8) | static_cast<std::uint64_t>(b[i]);
            if (payloadLen < 65536ULL) { sendWsCloseAndDisconnect(sess, 1002U); return; }
            hdrLen = 10;
        }

        if ((opcode & 0x08U) != 0U) {
            // Control frames MUST NOT be fragmented and MUST be <= 125 bytes (RFC 6455 §5.5)
            if (!fin || payloadLen > 125ULL) {
                sendWsCloseAndDisconnect(sess, 1002U);
                return;
            }
        } else {
            const std::uint64_t accum = sess.inFragmented
                ? static_cast<std::uint64_t>(sess.fragPayload.size())
                : 0ULL;
            if (payloadLen > kMaxWsMessageBytes || accum + payloadLen > kMaxWsMessageBytes) {
                sendWsCloseAndDisconnect(sess, 1009U); // Message Too Big
                return;
            }
        }

        const std::uint64_t totalNeeded = static_cast<std::uint64_t>(hdrLen) + 4ULL + payloadLen;
        if (static_cast<std::uint64_t>(sess.recvBuf.size()) < totalNeeded) {
            return; // Wait for remaining frame bytes
        }

        std::uint8_t maskKey[4];
        std::memcpy(maskKey, sess.recvBuf.constData() + hdrLen, 4);
        QByteArray payload = sess.recvBuf.mid(hdrLen + 4, static_cast<qsizetype>(payloadLen));
        sess.recvBuf.remove(0, static_cast<qsizetype>(totalNeeded));

        auto* pData = reinterpret_cast<std::uint8_t*>(payload.data());
        for (qsizetype i = 0; i < payload.size(); ++i) {
            pData[i] ^= maskKey[i & 3];
        }

        if (opcode == 0x9U) {
            sendWsFrame(sess.socket, 0xAU, payload, true);
            sess.socket->flush();
            continue;
        }
        if (opcode == 0xAU) continue;
        if (opcode == 0x8U) {
            if (payload.size() == 1) { sendWsCloseAndDisconnect(sess, 1002U); return; }
            std::uint16_t code = 1000U;
            if (payload.size() >= 2) {
                code = static_cast<std::uint16_t>((static_cast<std::uint16_t>(static_cast<std::uint8_t>(payload[0])) << 8) |
                                                  static_cast<std::uint16_t>(static_cast<std::uint8_t>(payload[1])));
                if (code < 1000U || code == 1004U || code == 1005U || code == 1006U ||
                    code == 1015U || (code >= 1016U && code < 3000U)) {
                    code = 1002U;
                }
            }
            sendWsCloseAndDisconnect(sess, code);
            return;
        }

        if (opcode == 0x1U || opcode == 0x2U) {
            if (sess.inFragmented) { sendWsCloseAndDisconnect(sess, 1002U); return; }
            if (fin) {
                handleCompleteMessage(sess, opcode, payload);
            } else {
                sess.inFragmented = true;
                sess.fragOpcode = opcode;
                sess.fragPayload = std::move(payload);
            }
        } else if (opcode == 0x0U) {
            if (!sess.inFragmented) { sendWsCloseAndDisconnect(sess, 1002U); return; }
            sess.fragPayload.append(payload);
            if (fin) {
                const std::uint8_t completedOp = sess.fragOpcode;
                const QByteArray completedData = std::move(sess.fragPayload);
                sess.fragPayload.clear();
                sess.inFragmented = false;
                handleCompleteMessage(sess, completedOp, completedData);
            }
        } else {
            sendWsCloseAndDisconnect(sess, 1002U);
            return;
        }
    }
}

void WebSocketRpcServer::handleCompleteMessage(ClientSession& sess, std::uint8_t opcode, const QByteArray& payload)
{
    if (!m_rpcServer || !sess.socket || sess.closing) return;

    QJsonObject respObj;
    QByteArray binAttachment;

    if (opcode == 0x1U) {
        QJsonParseError perr;
        const QJsonDocument jdoc = QJsonDocument::fromJson(payload, &perr);
        if (perr.error != QJsonParseError::NoError || !jdoc.isObject()) {
            respObj = QJsonObject{
                {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                {QStringLiteral("id"), QJsonValue::Null},
                {QStringLiteral("error"), QJsonObject{
                    {QStringLiteral("code"), kRpcParseError},
                    {QStringLiteral("message"), perr.errorString()}
                }}
            };
        } else {
            respObj = m_rpcServer->handleJsonRpcRequest(jdoc.object());
            binAttachment = m_rpcServer->takePendingBinaryAttachment();
        }
    } else if (opcode == 0x2U) {
        respObj = m_rpcServer->handleBinaryFrame(payload);
        binAttachment = m_rpcServer->takePendingBinaryAttachment();
    }

    // Strict Binary-Before-Text ordering (SPEC_WEB_P0 §4.2.3):
    if (!binAttachment.isEmpty()) {
        sendWsFrame(sess.socket, 0x2U, binAttachment, true);
    }
    if (!respObj.isEmpty()) {
        sendWsFrame(sess.socket, 0x1U, QJsonDocument(respObj).toJson(QJsonDocument::Compact), true);
    }
    sess.socket->flush();

    if (m_rpcServer->isShutdownRequested()) {
        sendWsCloseAndDisconnect(sess, 1000U);
        QTimer::singleShot(0, qApp, []() { QCoreApplication::exit(0); });
    }
}

} // namespace TubeCAD::Workspace

#endif // __EMSCRIPTEN__
