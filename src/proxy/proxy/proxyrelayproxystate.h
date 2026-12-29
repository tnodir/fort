#ifndef PROXYRELAYPROXYSTATE_H
#define PROXYRELAYPROXYSTATE_H

#include <QString>

// Of the proxy's connections relayed through it
struct ProxyRelayProxyState
{
    bool operator==(const ProxyRelayProxyState &o) const = default;

    bool isEmpty() const { return tunnelsCount == 0 && udpAssocsCount == 0 && !hasErrors(); }

    bool hasErrors() const { return errorTime != 0 || udpRefused; }

    // Of the old server: the counts stay till its connections close
    void clearErrors()
    {
        failed = false;
        looped = false;
        udpRefused = false;
        errorTime = 0;
        errorMessage.clear();
    }

    bool failed = false; // the last connection to the proxy failed, till a tunnel's start or
                         // the proxy's reply of the target's failure
    bool looped = false; // the last error is of the proxy's own program relayed to the proxy
    bool udpRefused = false; // the proxy refused UDP ASSOCIATE, till its server's change

    quint8 proxyId = 0;

    quint16 tunnelsCount = 0; // of the TCP connections after their handshakes
    quint16 udpAssocsCount = 0;

    qint64 errorTime = 0; // of the last error: msecs since the epoch, 0 when none

    QString errorMessage; // of the last error
};

#endif // PROXYRELAYPROXYSTATE_H
