#include "socks5handshake.h"

#include <QtEndian>

namespace {

inline constexpr char socksVersion = 0x05;
inline constexpr char authVersion = 0x01;

inline constexpr char methodNoAuth = 0x00;
inline constexpr char methodUserPassword = 0x02;

inline constexpr char addressIPv4 = 0x01;
inline constexpr char addressDomain = 0x03;
inline constexpr char addressIPv6 = 0x04;

inline constexpr int requestHeaderSize = 3; // VER, CMD, RSV
inline constexpr int replyHeaderSize = 3; // VER, REP, RSV
inline constexpr int portSize = 2;
inline constexpr int udpHeaderPrefixSize = 3; // RSV, FRAG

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

// The address field's size by its type, -1 if unknown
int addressFieldSize(const char *data)
{
    switch (data[0]) {
    case addressIPv4:
        return 4;
    case addressIPv6:
        return 16;
    case addressDomain:
        return 1 + quint8(data[1]);
    default:
        return -1;
    }
}

// Returns the size written with the type
int writeAddressField(const ProxyTarget &target, char *data)
{
    if (!target.hostName.isEmpty()) {
        const int nameSize = int(target.hostName.size());
        data[0] = addressDomain;
        data[1] = char(nameSize);
        memcpy(data + 2, target.hostName.constData(), nameSize);
        return 2 + nameSize;
    }

    if (target.address.protocol() == QAbstractSocket::IPv4Protocol) {
        data[0] = addressIPv4;
        qToBigEndian(target.address.toIPv4Address(), data + 1);
        return 1 + 4;
    }

    const Q_IPV6ADDR ip = target.address.toIPv6Address();
    data[0] = addressIPv6;
    memcpy(data + 1, ip.c, sizeof(ip.c));
    return 1 + int(sizeof(ip.c));
}

void readAddressField(char type, const char *field, ProxyTarget &target)
{
    switch (type) {
    case addressIPv4:
        target.address = QHostAddress(qFromBigEndian<quint32>(field));
        break;
    case addressIPv6:
        target.address = QHostAddress(reinterpret_cast<const quint8 *>(field));
        break;
    default:
        target.hostName = QByteArray(field + 1, quint8(field[0]));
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

Socks5Handshake::Socks5Handshake(
        const ProxyServer &proxy, const ProxyTarget &target, Command command) :
    ProxyHandshake(proxy, target), m_command(command)
{
}

bool Socks5Handshake::isTargetFailed() const
{
    if (!hasTarget())
        return false;

    switch (m_replyCode) {
    case ReplyNetworkUnreachable:
    case ReplyHostUnreachable:
    case ReplyConnectionRefused:
    case ReplyTtlExpired:
        return true;
    }

    return false;
}

bool Socks5Handshake::isTargetAwaited() const
{
    return hasTarget() && m_state == StateRequest;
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

std::unique_ptr<ProxyHandshake> Socks5Handshake::createUdpAssociate(const ProxyServer &proxy)
{
    ProxyTarget target;
    target.address = QHostAddress::AnyIPv4;

    return std::make_unique<Socks5Handshake>(proxy, target, CommandUdpAssociate);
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
    case StateRequest:
        return processRequestReply();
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
        startRequest();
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

    startRequest();

    return 2;
}

int Socks5Handshake::processRequestReply()
{
    if (input().size() < replyHeaderSize)
        return 0;

    if (input().at(0) != socksVersion || input().at(2) != 0x00) {
        setFailed("Not a SOCKS5 reply");
        return 0;
    }

    m_replyCode = byteAt(input(), 1);
    if (m_replyCode != ReplySucceeded) {
        setFailed(replyErrorString(m_replyCode));
        return 0;
    }

    const int addressSize = readAddress(
            input().constData() + replyHeaderSize, input().size() - replyHeaderSize, m_bound);
    if (addressSize < 0) {
        setFailed("Unknown SOCKS5 address type");
        return 0;
    }

    if (addressSize == 0)
        return 0;

    setDone();

    return replyHeaderSize + addressSize;
}

void Socks5Handshake::writeAuthRequest()
{
    m_state = StateAuth;

    writeOutput(authVersion + lengthPrefixed(userName()) + lengthPrefixed(password()));
}

void Socks5Handshake::startRequest()
{
    if (m_command == CommandNone) {
        setDone();
        return;
    }

    writeRequest();
}

void Socks5Handshake::writeRequest()
{
    m_state = StateRequest;

    char request[requestHeaderSize + addressMaxSize] = { socksVersion, m_command, 0x00 };
    const int addressSize = writeAddress(target(), request + requestHeaderSize);

    writeOutput(QByteArray(request, requestHeaderSize + addressSize));
}

int Socks5Handshake::writeAddress(const ProxyTarget &target, char *data)
{
    const int fieldSize = writeAddressField(target, data);

    qToBigEndian(target.port, data + fieldSize);

    return fieldSize + portSize;
}

int Socks5Handshake::readAddress(const char *data, int size, ProxyTarget &target)
{
    // The type and the domain's length
    if (size < 2)
        return 0;

    const int fieldSize = addressFieldSize(data);
    if (fieldSize < 0)
        return -1;

    const int addressSize = 1 + fieldSize + portSize;
    if (size < addressSize)
        return 0;

    readAddressField(data[0], data + 1, target);

    target.port = qFromBigEndian<quint16>(data + 1 + fieldSize);

    return addressSize;
}

int Socks5Handshake::writeUdpHeader(const ProxyTarget &target, char *data)
{
    memset(data, 0, udpHeaderPrefixSize);

    return udpHeaderPrefixSize + writeAddress(target, data + udpHeaderPrefixSize);
}

int Socks5Handshake::readUdpHeader(const char *data, int size, ProxyTarget &target)
{
    // The fragments aren't reassembled
    if (size < udpHeaderPrefixSize || data[2] != 0)
        return -1;

    const int addressSize =
            readAddress(data + udpHeaderPrefixSize, size - udpHeaderPrefixSize, target);
    if (addressSize <= 0)
        return -1;

    return udpHeaderPrefixSize + addressSize;
}
