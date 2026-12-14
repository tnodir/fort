#ifndef SOCKS5HANDSHAKE_H
#define SOCKS5HANDSHAKE_H

#include "proxyhandshake.h"

// RFC 1928, the user/password authentication by RFC 1929
class Socks5Handshake : public ProxyHandshake
{
public:
    enum Command : qint8 {
        CommandNone = 0x00, // the greeting and authentication only
        CommandConnect = 0x01,
        CommandUdpAssociate = 0x03,
    };

    enum ReplyCode : quint8 {
        ReplySucceeded = 0x00,
        ReplyNetworkUnreachable = 0x03,
        ReplyHostUnreachable = 0x04,
        ReplyConnectionRefused = 0x05,
        ReplyTtlExpired = 0x06,
        ReplyCommandNotSupported = 0x07,
    };

    explicit Socks5Handshake(
            const ProxyServer &proxy, const ProxyTarget &target, Command command = CommandConnect);

    // The reply's address: of the proxy's UDP relay for the UDP association
    const ProxyTarget &bound() const { return m_bound; }

    bool isUdpRefused() const override
    {
        return m_command == CommandUdpAssociate && m_replyCode == ReplyCommandNotSupported;
    }

    bool isTargetFailed() const override;

    bool isTargetAwaited() const override;

    void start() override;

    // Of the client's any address
    static std::unique_ptr<ProxyHandshake> createUdpAssociate(const ProxyServer &proxy);

    // ATYP, DST.ADDR (a domain prefixed by its length) and DST.PORT
    static constexpr int addressMaxSize = 1 + 1 + socks5FieldMaxSize + 2;

    // RSV, FRAG, then the address
    static constexpr int udpHeaderMaxSize = 3 + addressMaxSize;

    // The address of the request and of the UDP datagram's header, its host name of up to
    // socks5FieldMaxSize bytes. Returns the size written
    static int writeAddress(const ProxyTarget &target, char *data);

    // Returns the address' size: 0 if incomplete, -1 if of an unknown type
    static int readAddress(const char *data, int size, ProxyTarget &target);

    // The UDP datagram's header. Returns the size written
    static int writeUdpHeader(const ProxyTarget &target, char *data);

    // Returns the header's size, -1 if invalid or of a fragment
    static int readUdpHeader(const char *data, int size, ProxyTarget &target);

protected:
    int processReply() override;

private:
    // The UDP association's target is any address
    bool hasTarget() const { return m_command == CommandConnect; }

    bool checkFields();

    enum State : qint8 {
        StateMethod = 0,
        StateAuth,
        StateRequest,
    };

    int processMethodReply();
    int processAuthReply();
    int processRequestReply();

    void writeAuthRequest();
    void startRequest();
    void writeRequest();

private:
    State m_state = StateMethod;
    Command m_command = CommandConnect;
    quint8 m_replyCode = ReplySucceeded;

    ProxyTarget m_bound;
};

#endif // SOCKS5HANDSHAKE_H
