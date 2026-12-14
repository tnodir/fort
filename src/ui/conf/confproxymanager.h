#ifndef CONFPROXYMANAGER_H
#define CONFPROXYMANAGER_H

#include <QObject>

#include <functional>

#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>

#include "confmanagerbase.h"
#include "confnamescache.h"

class Proxy;

using walkProxiesCallback = bool(const Proxy &proxy);

class ConfProxyManager : public ConfManagerBase, public IocService
{
    Q_OBJECT

public:
    explicit ConfProxyManager(QObject *parent = nullptr);
    CLASS_DELETE_COPY_MOVE(ConfProxyManager)

    void setUp() override;

    QString proxyNameById(quint8 proxyId);
    QString proxyPasswordById(quint8 proxyId) const;

    virtual bool addOrUpdateProxy(Proxy &proxy);
    virtual bool deleteProxy(quint8 proxyId);
    virtual bool updateProxyName(quint8 proxyId, const QString &name);

    // The ini's default Proxy may be missing: by a failed save or an imported DB
    void resetMissingDefaultProxy();

    bool walkProxies(const std::function<walkProxiesCallback> &func) const;

    quint32 proxyLocalsMask();
    quint32 proxyUdpMask(); // of the SOCKS5 Proxies only

    // From a SELECT's first columns: the Proxy's fields but the password
    static void fillProxy(Proxy &proxy, const SqliteStmt &stmt);

signals:
    void proxyAdded();
    void proxyRemoved(quint8 proxyId, bool defaultReset);
    void proxyUpdated(quint8 proxyId);
    void proxyRenamed();

    void proxyMasksChanged();

protected:
    // Re-read by the next masks' call
    void resetProxyMasks() { m_proxyMasksValid = false; }

private:
    void checkProxyMasks();
    quint32 proxyIdsMask(const char *sql, const QVariantList &vars = {}) const;

    void setupProxyNamesCache();

    bool saveProxy(Proxy &proxy, bool isNew);

    bool resetDefaultProxy(quint8 proxyId);

private:
    bool m_proxyMasksValid = false;

    quint32 m_proxyLocalsMask = 0;
    quint32 m_proxyUdpMask = 0;

    ConfNamesCache m_proxyNamesCache;
};

#endif // CONFPROXYMANAGER_H
