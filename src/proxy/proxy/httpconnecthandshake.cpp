#include "httpconnecthandshake.h"

#include <algorithm>

namespace {

inline constexpr int replyHeadersMaxSize = 16 * 1024;

bool isStatusCode(const QByteArray &code)
{
    return code.size() == 3
            && std::all_of(code.begin(), code.end(), [](char c) { return c >= '0' && c <= '9'; });
}

// The status code's class digit of "HTTP/1.1 200 Connection established", 0 if invalid
char statusClass(const QByteArray &line)
{
    const QList<QByteArray> parts = line.split(' ');
    if (parts.size() < 2 || !parts.at(0).startsWith("HTTP/1."))
        return 0;

    const QByteArray &code = parts.at(1);

    return isStatusCode(code) ? code.at(0) : 0;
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
    const char status = statusClass(statusLine);

    // An interim reply precedes the final one
    if (status == '1') {
        return headersEnd + 4;
    }

    if (status != '2') {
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
