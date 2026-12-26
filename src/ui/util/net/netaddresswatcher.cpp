#include "netaddresswatcher.h"

#include <QLoggingCategory>

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2ipdef.h>

#include <iphlpapi.h>

namespace {

const QLoggingCategory LC("util.net.netAddressWatcher");

// Called in a system's thread
void NETIOAPI_API_ onAddressChange(
        PVOID context, PMIB_UNICASTIPADDRESS_ROW /*row*/, MIB_NOTIFICATION_TYPE /*type*/)
{
    auto watcher = static_cast<NetAddressWatcher *>(context);

    QMetaObject::invokeMethod(watcher, &NetAddressWatcher::addressesChanged, Qt::QueuedConnection);
}

}

NetAddressWatcher::NetAddressWatcher(QObject *parent) : QObject(parent) { }

NetAddressWatcher::~NetAddressWatcher()
{
    stop();
}

bool NetAddressWatcher::start()
{
    if (m_handle)
        return true;

    const DWORD res = NotifyUnicastIpAddressChange(
            AF_UNSPEC, &onAddressChange, this, /*InitialNotification=*/FALSE, &m_handle);

    if (res != NO_ERROR) {
        qCWarning(LC) << "Start error:" << res;
        m_handle = nullptr;
        return false;
    }

    return true;
}

void NetAddressWatcher::stop()
{
    if (!m_handle)
        return;

    // Waits for the running callbacks
    CancelMibChangeNotify2(m_handle);
    m_handle = nullptr;
}
