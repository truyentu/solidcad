// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/WebSocketRpcServer.h
// Layer 2 Lightweight & Secure RFC 6455 WebSocket JSON-RPC + Binary Frame Server over Qt6::Network (ZERO VTK/QtGui).
#pragma once

#ifndef __EMSCRIPTEN__

#include <TubeCAD/Workspace/SandboxRpcEngine.h>

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>

#include <cstdint>
#include <memory>
#include <vector>

class QTcpServer;
class QTcpSocket;

namespace TubeCAD::Workspace {

struct WebSocketServerOptions {
    QString host = QStringLiteral("127.0.0.1");
    quint16 port = 0; // 0 = OS ephemeral port
    QString sessionToken;
    QStringList allowedOrigins;
    QString allowedWorkspaceRoot;
    bool allowLan = false;
    bool allowUnauthenticatedLocal = false;
};

class WebSocketRpcServer : public QObject {
    Q_OBJECT
public:
    explicit WebSocketRpcServer(SandboxRpcServer* rpcServer, QObject* parent = nullptr);
    ~WebSocketRpcServer() override;

    bool start(const WebSocketServerOptions& opts, QString* outError = nullptr);
    void stop();

    bool isListening() const noexcept;
    QString listeningHost() const noexcept { return m_boundHost; }
    quint16 listeningPort() const noexcept { return m_boundPort; }
    const QString& sessionToken() const noexcept { return m_sessionToken; }
    QString wsUrl() const;

    static bool constantTimeEquals(const QByteArray& a, const QByteArray& b) noexcept;

private:
    struct ClientSession {
        QTcpSocket* socket = nullptr;
        bool upgraded = false;
        bool closing = false;
        QByteArray recvBuf;
        bool inFragmented = false;
        std::uint8_t fragOpcode = 0U;
        QByteArray fragPayload;
    };

    void onNewConnection();
    void onClientReadyRead(QTcpSocket* sock);
    void onClientDisconnected(QTcpSocket* sock);

    ClientSession* findSession(QTcpSocket* sock) noexcept;
    bool processHttpHandshake(ClientSession& sess);
    bool isOriginAllowed(const QString& origin) const;
    bool isTokenAuthorized(const QString& requestTarget, const QString& authHeader) const;
    void processWebSocketFrames(ClientSession& sess);
    void handleCompleteMessage(ClientSession& sess, std::uint8_t opcode, const QByteArray& payload);
    void sendRawHttpReject(QTcpSocket* sock, int statusCode, const char* statusText);
    void sendWsFrame(QTcpSocket* sock, std::uint8_t opcode, const QByteArray& payload, bool fin = true);
    void sendWsCloseAndDisconnect(ClientSession& sess, std::uint16_t closeCode);

    SandboxRpcServer* m_rpcServer = nullptr;
    QTcpServer* m_tcpServer = nullptr;
    WebSocketServerOptions m_opts;
    QString m_boundHost;
    quint16 m_boundPort = 0;
    QString m_sessionToken;
    std::vector<std::unique_ptr<ClientSession>> m_sessions;
};

} // namespace TubeCAD::Workspace

#endif // __EMSCRIPTEN__
