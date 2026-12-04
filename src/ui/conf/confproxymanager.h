#ifndef CONFPROXYMANAGER_H
#define CONFPROXYMANAGER_H

#include <QHash>
#include <QObject>

#include <functional>

#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>

#include "confmanagerbase.h"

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

    bool walkProxies(const std::function<walkProxiesCallback> &func) const;

    quint32 proxyLocalsMask() const;

signals:
    void proxyAdded();
    void proxyRemoved(quint8 proxyId);
    void proxyUpdated();

    void proxyLocalsMaskChanged();

private:
    void setupProxyNamesCache();
    void clearProxyNamesCache();

    bool saveProxy(Proxy &proxy, bool isNew);

    static void fillProxy(Proxy &proxy, const SqliteStmt &stmt);

private:
    mutable QHash<quint8, QString> m_proxyNamesCache;
};

#endif // CONFPROXYMANAGER_H
