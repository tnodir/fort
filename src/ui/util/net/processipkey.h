#ifndef PROCESSIPKEY_H
#define PROCESSIPKEY_H

#include <common/common_types.h>

#include <util/byteskey.h>

// A process's remote address
struct ProcessIpKey : BytesKey<ProcessIpKey>
{
    ProcessIpKey(quint32 processId, const ip_addr_t &remoteIp, bool isRemoteIPv6) :
        pid(processId), isIPv6(isRemoteIPv6)
    {
        if (isIPv6) {
            ip.v6 = remoteIp.v6;
        } else {
            ip.v4 = remoteIp.v4;
        }
    }

    quint32 pid = 0;
    quint32 isIPv6 = 0;
    ip_addr_t ip { .data = {} };
};

static_assert(sizeof(ProcessIpKey) == 8 + sizeof(ip_addr_t), "ProcessIpKey has padding");

#endif // PROCESSIPKEY_H
