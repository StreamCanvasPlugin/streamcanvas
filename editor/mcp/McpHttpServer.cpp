#include "McpHttpServer.h"

#include <QHostAddress>
#include <QTcpSocket>
#include <QUrl>

#include <nlohmann/json.hpp>

#include "McpTools.h"

using json = nlohmann::json;

namespace {

constexpr int kMaxHeaderBytes = 64 * 1024;
constexpr qint64 kMaxBodyBytes = 8 * 1024 * 1024;

const char* reasonPhrase(int status)
{
    switch (status) {
    case 200: return "OK";
    case 202: return "Accepted";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 411: return "Length Required";
    case 413: return "Payload Too Large";
    case 431: return "Request Header Fields Too Large";
    case 500: return "Internal Server Error";
    case 501: return "Not Implemented";
    default:  return "Error";
    }
}

bool isLoopbackHost(const QString& host)
{
    const QString h = host.toLower();
    return h == "localhost" || h == "127.0.0.1" || h == "::1";
}

}  // namespace

McpHttpServer::McpHttpServer(McpTools* tools, QObject* parent)
    : QTcpServer(parent), m_tools(tools)
{
    connect(this, &QTcpServer::newConnection, this, &McpHttpServer::onNewConnection);
}

McpHttpServer::~McpHttpServer() { stop(); }

bool McpHttpServer::start(quint16 port, QString* error)
{
    stop();
    if (!listen(QHostAddress::LocalHost, port)) {
        if (error) *error = errorString();
        return false;
    }
    return true;
}

void McpHttpServer::stop()
{
    close();
    const auto socks = m_buffers.keys();
    m_buffers.clear();
    for (QTcpSocket* s : socks) {
        s->disconnect(this);
        s->abort();
        s->deleteLater();
    }
}

void McpHttpServer::onNewConnection()
{
    while (QTcpSocket* sock = nextPendingConnection()) {
        m_buffers.insert(sock, {});
        connect(sock, &QTcpSocket::readyRead, this, [this, sock] { onReadyRead(sock); });
        connect(sock, &QTcpSocket::disconnected, this, [this, sock] {
            m_buffers.remove(sock);
            sock->deleteLater();
        });
    }
}

void McpHttpServer::onReadyRead(QTcpSocket* sock)
{
    auto it = m_buffers.find(sock);
    if (it == m_buffers.end()) return;
    it.value().append(sock->readAll());
    processBuffer(sock);
}

void McpHttpServer::respond(QTcpSocket* sock, int status, const QByteArray& body,
                            const QByteArray& extraHeaders, bool close)
{
    QByteArray out = "HTTP/1.1 " + QByteArray::number(status) + ' ' + reasonPhrase(status) + "\r\n";
    out += extraHeaders;
    out += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    if (close) out += "Connection: close\r\n";
    out += "\r\n";
    out += body;
    sock->write(out);
    if (close) sock->disconnectFromHost();
}

void McpHttpServer::processBuffer(QTcpSocket* sock)
{
    // A response may close the socket, so re-check that it is still tracked each pass.
    while (m_buffers.contains(sock)) {
        QByteArray& buf = m_buffers[sock];

        const int headerEnd = buf.indexOf("\r\n\r\n");
        if (headerEnd < 0) {
            if (buf.size() > kMaxHeaderBytes) {
                buf.clear();
                respond(sock, 431, {}, {}, true);
            }
            return;
        }
        if (headerEnd > kMaxHeaderBytes) {
            buf.clear();
            respond(sock, 431, {}, {}, true);
            return;
        }

        // Request line and headers (names lower-cased).
        const QList<QByteArray> lines = buf.left(headerEnd).split('\n');
        const QList<QByteArray> reqLine = lines.first().trimmed().split(' ');
        if (reqLine.size() != 3 || !reqLine[2].startsWith("HTTP/1.")) {
            buf.clear();
            respond(sock, 400, {}, {}, true);
            return;
        }
        const QByteArray method = reqLine[0];
        const QByteArray target = reqLine[1];
        const bool http10 = reqLine[2] == "HTTP/1.0";

        QHash<QByteArray, QByteArray> headers;
        for (int i = 1; i < lines.size(); ++i) {
            const int colon = lines[i].indexOf(':');
            if (colon <= 0) continue;
            headers.insert(lines[i].left(colon).trimmed().toLower(), lines[i].mid(colon + 1).trimmed());
        }

        if (headers.contains("transfer-encoding")) {
            buf.clear();
            respond(sock, 501, {}, {}, true);   // chunked bodies are not supported
            return;
        }
        if (method == "POST" && !headers.contains("content-length")) {
            buf.clear();
            respond(sock, 411, {}, {}, true);
            return;
        }
        qint64 contentLength = 0;
        if (headers.contains("content-length")) {
            bool ok = false;
            contentLength = headers["content-length"].toLongLong(&ok);
            if (!ok || contentLength < 0) {
                buf.clear();
                respond(sock, 400, {}, {}, true);
                return;
            }
        }
        if (contentLength > kMaxBodyBytes) {
            buf.clear();
            respond(sock, 413, {}, {}, true);
            return;
        }

        const qint64 total = headerEnd + 4 + contentLength;
        if (buf.size() < total) return;   // wait for the rest of the body

        const QByteArray body = buf.mid(headerEnd + 4, contentLength);
        buf.remove(0, total);

        const QByteArray connHeader = headers.value("connection").toLower();
        const bool close = connHeader == "close" || (http10 && connHeader != "keep-alive");

        // DNS-rebinding and cross-site protection.
        if (headers.contains("origin") &&
            !isLoopbackHost(QUrl(QString::fromLatin1(headers["origin"])).host())) {
            respond(sock, 403, {}, {}, close);
        } else if (headers.contains("host") &&
                   !isLoopbackHost(QUrl("http://" + QString::fromLatin1(headers["host"])).host())) {
            respond(sock, 403, {}, {}, close);
        } else {
            const QByteArray path = target.left(target.indexOf('?') < 0 ? target.size() : target.indexOf('?'));
            if (path != "/mcp") {
                respond(sock, 404, {}, {}, close);
            } else if (method != "POST") {
                respond(sock, 405, {}, "Allow: POST\r\n", close);
            } else if (headers.contains("mcp-protocol-version") &&
                       headers["mcp-protocol-version"] != "2025-06-18" &&
                       headers["mcp-protocol-version"] != "2025-03-26") {
                const json err = {{"jsonrpc", "2.0"}, {"id", nullptr},
                                  {"error", {{"code", -32600},
                                             {"message", "Unsupported MCP-Protocol-Version. "
                                                         "Supported: 2025-06-18, 2025-03-26"}}}};
                respond(sock, 400, QByteArray::fromStdString(err.dump()),
                        "Content-Type: application/json\r\n", close);
            } else {
                const json req = json::parse(body.constData(), body.constData() + body.size(), nullptr, false);
                if (req.is_discarded()) {
                    const json err = {{"jsonrpc", "2.0"}, {"id", nullptr},
                                      {"error", {{"code", -32700}, {"message", "Parse error"}}}};
                    respond(sock, 400, QByteArray::fromStdString(err.dump()),
                            "Content-Type: application/json\r\n", close);
                } else {
                    try {
                        const std::optional<json> res = m_tools->handle(req);
                        if (res)
                            respond(sock, 200,
                                    QByteArray::fromStdString(res->dump(-1, ' ', false,
                                                                        json::error_handler_t::replace)),
                                    "Content-Type: application/json\r\n", close);
                        else
                            respond(sock, 202, {}, {}, close);
                    } catch (const std::exception& e) {
                        const json err = {{"jsonrpc", "2.0"}, {"id", nullptr},
                                          {"error", {{"code", -32603}, {"message", e.what()}}}};
                        respond(sock, 500, QByteArray::fromStdString(err.dump(-1, ' ', false,
                                                                              json::error_handler_t::replace)),
                                "Content-Type: application/json\r\n", close);
                    }
                }
            }
        }
        if (close) return;
    }
}
