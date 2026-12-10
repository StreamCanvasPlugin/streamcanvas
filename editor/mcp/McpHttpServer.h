#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QTcpServer>

class McpTools;
class QTcpSocket;

// Minimal HTTP/1.1 server for the MCP "streamable HTTP" transport, restricted to
// POST /mcp on the loopback interface. It lives on the GUI thread and calls
// McpTools synchronously. It does not own `tools`.
class McpHttpServer : public QTcpServer {
    Q_OBJECT
public:
    explicit McpHttpServer(McpTools* tools, QObject* parent = nullptr);
    ~McpHttpServer() override;

    // Listens on 127.0.0.1 only. Port 0 picks a free port (see port()).
    bool start(quint16 port, QString* error = nullptr);
    // Closes the listener and every open connection.
    void stop();
    quint16 port() const { return serverPort(); }

private:
    void onNewConnection();
    void onReadyRead(QTcpSocket* sock);
    // Handles as many complete requests as the buffer holds.
    void processBuffer(QTcpSocket* sock);
    void respond(QTcpSocket* sock, int status, const QByteArray& body = {},
                 const QByteArray& extraHeaders = {}, bool close = false);

    McpTools* m_tools;
    QHash<QTcpSocket*, QByteArray> m_buffers;
};
