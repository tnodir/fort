#ifndef CONFBINDMANAGER_H
#define CONFBINDMANAGER_H

#include <QObject>

#include <functional>

#include <common/fortconf.h>

#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>
#include <util/net/netadapter.h>
#include <util/net/netaddresswatcher.h>
#include <util/triggertimer.h>

#include "confmanagerbase.h"
#include "confnamescache.h"

class Bind;

using walkBindsCallback = bool(const Bind &bind);

class ConfBindManager : public ConfManagerBase, public IocService
{
    Q_OBJECT

public:
    explicit ConfBindManager(QObject *parent = nullptr);
    CLASS_DELETE_COPY_MOVE(ConfBindManager)

    void setUp() override;

    virtual bool addOrUpdateBind(Bind &bind);
    virtual bool deleteBind(quint8 bindId);

    QString bindNameById(quint8 bindId);

    bool walkBinds(const std::function<walkBindsCallback> &func) const;

    // The driver's current addresses of the Binds' interfaces
    const FORT_CONF_BINDS &driverBinds();

    // Of a Bind; null: no such interface now
    NetAdapter adapterByGuid(const QString &guid);

    // From a SELECT's first columns
    static void fillBind(Bind &bind, const SqliteStmt &stmt);

signals:
    void bindAdded();
    void bindRemoved(quint8 bindId);
    void bindUpdated(quint8 bindId);

    // By the edited Binds or their interfaces' addresses
    void driverBindsChanged();

protected:
    virtual QVector<NetAdapter> loadAdapters() const;

    // Re-read by the next driverBinds()
    void resetDriverBinds() { m_driverBindsValid = false; }

    void onAddressesChanged();

private:
    void setupAddressWatcher();

    void setupBindNamesCache();

    void checkDriverBindsLoaded();
    void loadDriverBinds();
    void addDriverBind(FORT_CONF_BINDS &binds, const Bind &bind) const;

    void checkDriverBindsChanged(const FORT_CONF_BINDS &oldBinds);

    bool saveBind(Bind &bind, bool isNew);

private:
    bool m_driverBindsValid = false;

    FORT_CONF_BINDS m_driverBinds = {};

    QVector<NetAdapter> m_adapters;

    ConfNamesCache m_bindNamesCache;

    NetAddressWatcher m_addressWatcher;
    TriggerTimer m_addressesChangedTimer;
};

#endif // CONFBINDMANAGER_H
