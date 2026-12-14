#ifndef PROXYRELAYPROXYSTATE_H
#define PROXYRELAYPROXYSTATE_H

#include <QString>

// Of the proxy's connections relayed through it
struct ProxyRelayProxyState
{
    bool operator==(const ProxyRelayProxyState &o) const = default;

    bool isEmpty() const { return tunnelsCount == 0 && udpAssocsCount == 0 && errorTime == 0; }

    // Of the old server: the counts stay till its connections close
    void clearErrors()
    {
        failed = false;
        errorTime = 0;
        errorMessage.clear();
    }

    bool failed = false; // the last connection to the proxy failed, till a tunnel's start

    quint8 proxyId = 0;

    quint16 tunnelsCount = 0; // of the TCP connections after their handshakes
    quint16 udpAssocsCount = 0;

    qint64 errorTime = 0; // of the last error: msecs since the epoch, 0 when none

    QString errorMessage; // of the last error
};

#endif // PROXYRELAYPROXYSTATE_H
