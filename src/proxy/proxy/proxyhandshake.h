#ifndef PROXYHANDSHAKE_H
#define PROXYHANDSHAKE_H

#include <QByteArray>
#include <QString>

#include <memory>

#include "proxyserver.h"

// The client's side of the proxy's protocol, till the tunnel to the target is open
class ProxyHandshake
{
public:
    enum Status : qint8 {
        StatusProgress = 0,
        StatusDone,
        StatusFailed,
    };

    explicit ProxyHandshake(const ProxyServer &proxy, const ProxyTarget &target);
    virtual ~ProxyHandshake() = default;
    Q_DISABLE_COPY_MOVE(ProxyHandshake)

    bool isDone() const { return m_status == StatusDone; }
    bool isFailed() const { return m_status == StatusFailed; }

    const QString &errorString() const { return m_errorString; }

    // The SOCKS5 proxy refused the UDP association: "Command not supported"
    virtual bool isUdpRefused() const { return false; }

    // The proxy failed to connect to the target: not the proxy's error
    virtual bool isTargetFailed() const { return false; }

    // The proxy connects to the target: the reply's delay is the target's
    virtual bool isTargetAwaited() const { return false; }

    // Writes the first request to the output
    virtual void start() = 0;

    // The bytes to send to the proxy
    QByteArray takeOutput();

    // Returns the count of the proxy's bytes taken: the rest after the done reply are the target's
    int processInput(const char *data, int size);

    static std::unique_ptr<ProxyHandshake> create(
            const ProxyServer &proxy, const ProxyTarget &target);

    // Of the proxy's failure to connect to the target
    static QString targetErrorString(const QString &errorString)
    {
        return "Target error: " + errorString;
    }

    // Of the proxy's connecting to the target taking too long
    static QString targetTimeoutString() { return "Connection timeout"; }

    // Of the proxy's connection or handshake taking too long
    static QString proxyTimeoutString(bool connected)
    {
        return connected ? "Proxy handshake timeout" : "Proxy connection timeout";
    }

protected:
    const QByteArray &userName() const { return m_userName; }
    const QByteArray &password() const { return m_password; }
    const ProxyTarget &target() const { return m_target; }

    const QByteArray &input() const { return m_input; }

    // Returns the size of the input's complete reply, 0 if incomplete or failed
    virtual int processReply() = 0;

    void writeOutput(const QByteArray &data) { m_output.append(data); }

    void setDone() { m_status = StatusDone; }
    void setFailed(const QString &errorString);

private:
    Status m_status = StatusProgress;

    QByteArray m_userName;
    QByteArray m_password;

    ProxyTarget m_target;

    QByteArray m_input;
    QByteArray m_output;

    QString m_errorString;
};

#endif // PROXYHANDSHAKE_H
