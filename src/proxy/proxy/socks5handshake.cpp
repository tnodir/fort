#include "socks5handshake.h"

#include <QtEndian>

namespace {

inline constexpr char socksVersion = 0x05;
inline constexpr char authVersion = 0x01;

inline constexpr char methodNoAuth = 0x00;
inline constexpr char methodUserPassword = 0x02;

inline constexpr char commandConnect = 0x01;

inline constexpr char addressIPv4 = 0x01;
inline constexpr char addressDomain = 0x03;
inline constexpr char addressIPv6 = 0x04;

inline constexpr int replyHeaderSize = 4; // VER, REP, RSV, ATYP
inline constexpr int replyPortSize = 2;

quint8 byteAt(const QByteArray &data, int index)
{
    return quint8(data.at(index));
}

QByteArray bytes(std::initializer_list<char> list)
{
    return QByteArray(list.begin(), qsizetype(list.size()));
}

// Checked by isFieldTooLong()
QByteArray lengthPrefixed(const QByteArray &data)
{
    return char(data.size()) + data;
}

bool isFieldTooLong(const QByteArray &data)
{
    return data.size() > socks5FieldMaxSize;
}

// The connect reply's size by its address type, 0 if unknown
int connectReplySize(const QByteArray &input)
{
    switch (input.at(3)) {
    case addressIPv4:
        return replyHeaderSize + 4 + replyPortSize;
    case addressIPv6:
        return replyHeaderSize + 16 + replyPortSize;
    case addressDomain:
        return replyHeaderSize + 1 + byteAt(input, 4) + replyPortSize;
    default:
        return 0;
    }
}

QString replyErrorString(quint8 code)
{
    static const char *const texts[] = {
        nullptr,
        "General SOCKS server failure",
        "Connection not allowed by ruleset",
        "Network unreachable",
        "Host unreachable",
        "Connection refused",
        "TTL expired",
        "Command not supported",
        "Address type not supported",
    };

    if (code < std::size(texts)) {
        return QString::fromLatin1(texts[code]);
    }

    return QStringLiteral("SOCKS reply code %1").arg(code);
}

}

void Socks5Handshake::start()
{
    if (!checkFields())
        return;

    QByteArray request = bytes({ socksVersion, 0x01, methodNoAuth });

    if (!userName().isEmpty()) {
        request[1] = 0x02;
        request.append(methodUserPassword);
    }

    writeOutput(request);
}

bool Socks5Handshake::checkFields()
{
    // RFC 1929: of 1...255 bytes
    if (!userName().isEmpty() && password().isEmpty()) {
        setFailed("Empty SOCKS5 password of the user name");
        return false;
    }

    for (const QByteArray *field : { &userName(), &password(), &target().hostName }) {
        if (isFieldTooLong(*field)) {
            setFailed("Too long SOCKS5 user name, password or host name");
            return false;
        }
    }
    return true;
}

int Socks5Handshake::processReply()
{
    switch (m_state) {
    case StateMethod:
        return processMethodReply();
    case StateAuth:
        return processAuthReply();
    case StateConnect:
        return processConnectReply();
    }

    return 0;
}

int Socks5Handshake::processMethodReply()
{
    if (input().size() < 2)
        return 0;

    if (input().at(0) != socksVersion) {
        setFailed("Not a SOCKS5 proxy");
        return 0;
    }

    const char method = input().at(1);

    if (method == methodUserPassword && !userName().isEmpty()) {
        writeAuthRequest();
    } else if (method == methodNoAuth) {
        writeConnectRequest();
    } else {
        setFailed("No acceptable SOCKS5 authentication method");
        return 0;
    }

    return 2;
}

int Socks5Handshake::processAuthReply()
{
    if (input().size() < 2)
        return 0;

    // Some servers reply with the SOCKS version
    const char version = input().at(0);
    if (version != authVersion && version != socksVersion) {
        setFailed("Not a SOCKS5 authentication reply");
        return 0;
    }

    if (input().at(1) != 0) {
        setFailed("SOCKS5 authentication failed");
        return 0;
    }

    writeConnectRequest();

    return 2;
}

int Socks5Handshake::processConnectReply()
{
    if (input().size() < replyHeaderSize + 1)
        return 0;

    if (input().at(0) != socksVersion || input().at(2) != 0x00) {
        setFailed("Not a SOCKS5 reply");
        return 0;
    }

    const quint8 code = byteAt(input(), 1);
    if (code != 0) {
        setFailed(replyErrorString(code));
        return 0;
    }

    const int replySize = connectReplySize(input());
    if (replySize == 0) {
        setFailed("Unknown SOCKS5 address type");
        return 0;
    }

    if (input().size() < replySize)
        return 0;

    setDone();

    return replySize;
}

void Socks5Handshake::writeAuthRequest()
{
    m_state = StateAuth;

    writeOutput(authVersion + lengthPrefixed(userName()) + lengthPrefixed(password()));
}

void Socks5Handshake::writeConnectRequest()
{
    m_state = StateConnect;

    QByteArray request = bytes({ socksVersion, commandConnect, 0x00 });

    const ProxyTarget &t = target();

    if (!t.hostName.isEmpty()) {
        request += addressDomain + lengthPrefixed(t.hostName);
    } else if (t.address.protocol() == QAbstractSocket::IPv4Protocol) {
        const quint32 ip = qToBigEndian(t.address.toIPv4Address());
        request += addressIPv4 + QByteArray(reinterpret_cast<const char *>(&ip), sizeof(ip));
    } else {
        const Q_IPV6ADDR ip = t.address.toIPv6Address();
        request += addressIPv6 + QByteArray(reinterpret_cast<const char *>(ip.c), sizeof(ip.c));
    }

    const quint16 port = qToBigEndian(t.port);
    request += QByteArray(reinterpret_cast<const char *>(&port), sizeof(port));

    writeOutput(request);
}
