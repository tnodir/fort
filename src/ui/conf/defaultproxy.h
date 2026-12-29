#ifndef DEFAULTPROXY_H
#define DEFAULTPROXY_H

#include <QtGlobal>

// The Proxy switched at once for all Programs using it
struct DefaultProxy
{
    bool operator==(const DefaultProxy &o) const = default;

    // Of the Programs without a selected Proxy and of the ones not in the list
    quint8 unsetProxyId() const { return allPrograms ? proxyId : 0; }

    bool allPrograms = false; // else of the Programs selecting it only

    quint8 proxyId = 0; // 0: Off
};

#endif // DEFAULTPROXY_H
