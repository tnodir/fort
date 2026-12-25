#pragma once

#include <QTcpServer>
#include <QTcpSocket>

#include <memory>

struct HttpRequest
{
    QByteArray header; // in lower case
    QByteArray body;
};

struct HttpResponse
{
    int status = 200;
    QByteArray headerLines; // each one ends with "\r\n"
    QByteArray body;
};

// An HTTP/1.1 server of the local host
class HttpServer
{
public:
    explicit HttpServer(QTcpServer *server = new QTcpServer()) : m_server(server)
    {
        m_server->listen(QHostAddress::LocalHost);

        QObject::connect(server, &QTcpServer::pendingConnectionAvailable, server,
                [&] { acceptConnections(); });
    }
    virtual ~HttpServer() = default;

    Q_DISABLE_COPY_MOVE(HttpServer)

    quint16 port() const { return m_server->serverPort(); }

public:
    bool isAborting = false; // the connections instead of the responses

    QList<HttpRequest> requests;

protected:
    virtual HttpResponse createResponse(const HttpRequest &request) = 0;

    virtual void writeBody(QTcpSocket *socket, const QByteArray &body) { socket->write(body); }

private:
    void acceptConnections()
    {
        while (QTcpSocket *socket = m_server->nextPendingConnection()) {
            QObject::connect(
                    socket, &QTcpSocket::readyRead, socket, [=, this] { readRequest(socket); });
        }
    }

    void readRequest(QTcpSocket *socket)
    {
        const QByteArray data = socket->peek(socket->bytesAvailable());

        const qsizetype headerSize = data.indexOf("\r\n\r\n") + 4;
        if (headerSize < 4)
            return;

        const QByteArray header = data.left(headerSize).toLower();
        const QByteArray lengthKey = "content-length:";
        const qsizetype lengthPos = header.indexOf(lengthKey);
        const qsizetype bodySize =
                (lengthPos < 0) ? 0 : atoi(header.constData() + lengthPos + lengthKey.size());

        if (data.size() < headerSize + bodySize)
            return;

        socket->readAll();

        const HttpRequest request = { header, data.mid(headerSize, bodySize) };
        requests.append(request);

        if (isAborting) {
            socket->abort();
            return;
        }

        writeResponse(socket, createResponse(request));
    }

    void writeResponse(QTcpSocket *socket, const HttpResponse &response)
    {
        socket->write("HTTP/1.1 " + QByteArray::number(response.status) + " Status\r\n"
                + response.headerLines
                + "Content-Length: " + QByteArray::number(response.body.size()) + "\r\n\r\n");

        writeBody(socket, response.body);
    }

private:
    std::unique_ptr<QTcpServer> m_server;
};
