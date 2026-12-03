#include "httpconnecthandshake.h"

#include <algorithm>

namespace {

inline constexpr int replyHeadersMaxSize = 16 * 1024;

// "2xx"
bool isSuccessStatusCode(const QByteArray &code)
{
    if (code.size() != 3 || code.at(0) != '2')
        return false;

    return std::all_of(code.begin(), code.end(), [](char c) { return c >= '0' && c <= '9'; });
}

// "HTTP/1.1 200 Connection established"
bool isSuccessStatusLine(const QByteArray &line)
{
    const QList<QByteArray> parts = line.split(' ');

    return parts.size() >= 2 && parts.at(0).startsWith("HTTP/1.")
            && isSuccessStatusCode(parts.at(1));
}

}

void HttpConnectHandshake::start()
{
    const QByteArray authority = targetAuthority();

    QByteArray request = "CONNECT " + authority + " HTTP/1.1\r\nHost: " + authority + "\r\n";

    if (!userName().isEmpty()) {
        const QByteArray credentials = userName() + ':' + password();
        request += "Proxy-Authorization: Basic " + credentials.toBase64() + "\r\n";
    }

    request += "\r\n";

    writeOutput(request);
}

int HttpConnectHandshake::processReply()
{
    const int headersEnd = input().indexOf("\r\n\r\n");
    if (headersEnd < 0) {
        if (input().size() > replyHeadersMaxSize) {
            setFailed("Too long HTTP proxy reply");
        }
        return 0;
    }

    const QByteArray statusLine = input().left(input().indexOf("\r\n"));

    if (!isSuccessStatusLine(statusLine)) {
        setFailed("HTTP proxy reply: " + QString::fromLatin1(statusLine.left(128)));
        return 0;
    }

    setDone();

    return headersEnd + 4;
}

QByteArray HttpConnectHandshake::targetAuthority() const
{
    const ProxyTarget &t = target();

    QByteArray host = t.hostName;
    if (host.isEmpty()) {
        host = t.address.toString().toLatin1();

        if (t.address.protocol() == QAbstractSocket::IPv6Protocol) {
            host = '[' + host + ']';
        }
    }

    return host + ':' + QByteArray::number(t.port);
}
