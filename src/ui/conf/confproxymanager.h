#ifndef CONFPROXYMANAGER_H
#define CONFPROXYMANAGER_H

#include <QObject>

#include <functional>

#include <common/fortconf.h>

#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>

#include "confmanagerbase.h"
#include "confnamescache.h"

class Proxy;
struct DefaultProxy;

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

    bool setDefaultProxy(const DefaultProxy &defaultProxy);

    // The ini's default Proxy may be missing: by a failed save or an imported DB
    void resetMissingDefaultProxy();

    bool loadProxyById(Proxy &proxy, int proxyId) const;

    bool walkProxies(const std::function<walkProxiesCallback> &func) const;

    // The driver's masks and Zones of the Proxies, without the relay's ports
    const FORT_CONF_PROXIES &proxyMasks();

    // The Proxies taking the Programs' DNS queries: not in the driver's conf
    quint32 proxyDnsMask();

    // From a SELECT's first columns: the Proxy's fields but the password
    static void fillProxy(Proxy &proxy, const SqliteStmt &stmt);

signals:
    void proxyAdded();
    void proxyRemoved(quint8 proxyId, bool defaultReset);
    void proxyUpdated(quint8 proxyId);
    void proxyRenamed();

    void proxyMasksChanged();

    // Of proxyDnsMask()
    void proxyDnsMaskChanged();

protected:
    // Re-read by the next masks' call
    void resetProxyMasks() { m_proxyMasksValid = false; }

private:
    void onImported();

    void checkProxyMasksLoaded();
    void loadProxyMasks();

    void setupProxyNamesCache();

    bool saveProxy(Proxy &proxy, bool isNew);

    bool resetDefaultProxy(quint8 proxyId);

    void checkProxyDnsMaskChanged(quint32 oldDnsMask);

private:
    bool m_proxyMasksValid = false;

    quint32 m_proxyDnsMask = 0;

    FORT_CONF_PROXIES m_proxyMasks = {};

    ConfNamesCache m_proxyNamesCache;
};

#endif // CONFPROXYMANAGER_H
