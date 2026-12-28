#include "confbindmanager.h"

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <conf/bind.h>
#include <fortglobal.h>
#include <util/conf/confutil.h>
#include <util/dateutil.h>

#include "confmanager.h"

namespace {

const char *const sqlSelectBinds = "SELECT bind_id, bind_udp, name, adapter_guid, mod_time"
                                   "  FROM bind"
                                   "  ORDER BY bind_id;";

const char *const sqlInsertBind =
        "INSERT INTO bind(bind_id, bind_udp, name, adapter_guid, mod_time)"
        "  VALUES(?1, ?2, ?3, ?4, ?5);";

const char *const sqlUpdateBind = "UPDATE bind"
                                  "  SET bind_udp = ?2, name = ?3, adapter_guid = ?4, mod_time = ?5"
                                  "  WHERE bind_id = ?1;";

const char *const sqlSelectBindIds = "SELECT bind_id FROM bind"
                                     "  WHERE bind_id <= ?1 ORDER BY bind_id;";

const char *const sqlDeleteBind = "DELETE FROM bind WHERE bind_id = ?1;";

const char *const sqlDeleteAppBind = "UPDATE app SET bind_id = NULL WHERE bind_id = ?1;";

const char *const sqlSelectBindNameById = "SELECT name FROM bind WHERE bind_id = ?1;";

bool isDriverBindsEqual(const FORT_CONF_BINDS &a, const FORT_CONF_BINDS &b)
{
    return a.udp_mask == b.udp_mask && memcmp(a.ip4, b.ip4, sizeof(a.ip4)) == 0
            && memcmp(a.ip6, b.ip6, sizeof(a.ip6)) == 0;
}

}

ConfBindManager::ConfBindManager(QObject *parent) :
    ConfManagerBase(parent), m_bindNamesCache(sqlSelectBindNameById)
{
    setupBindNamesCache();
}

void ConfBindManager::setUp()
{
    m_bindNamesCache.setUp();

    auto confManager = Fort::dependency<ConfManager>();

    connect(confManager, &ConfManager::imported, this, &ConfBindManager::resetDriverBinds);

    setupAddressWatcher();
}

void ConfBindManager::setupAddressWatcher()
{
    // An interface's connection changes its addresses one by one
    connect(&m_addressWatcher, &NetAddressWatcher::addressesChanged, &m_addressesChangedTimer,
            &TriggerTimer::startTrigger);

    connect(&m_addressesChangedTimer, &QTimer::timeout, this, &ConfBindManager::onAddressesChanged);

    m_addressWatcher.start();
}

void ConfBindManager::setupBindNamesCache()
{
    auto cache = &m_bindNamesCache;

    // A cached missing Bind's id may be reused
    connect(this, &ConfBindManager::bindAdded, cache, &ConfNamesCache::clear);
    connect(this, &ConfBindManager::bindRemoved, cache, &ConfNamesCache::clear);
    connect(this, &ConfBindManager::bindUpdated, cache, &ConfNamesCache::clear);
}

bool ConfBindManager::addOrUpdateBind(Bind &bind)
{
    const FORT_CONF_BINDS oldBinds = driverBinds();

    const bool isNew = (bind.bindId == 0);

    if (!saveBind(bind, isNew))
        return false;

    resetDriverBinds();

    if (isNew) {
        emit bindAdded();
    } else {
        emit bindUpdated(bind.bindId);
    }

    checkDriverBindsChanged(oldBinds);

    return true;
}

bool ConfBindManager::deleteBind(quint8 bindId)
{
    bool ok = false;

    beginWriteTransaction();

    const QVariantList vars = { bindId };

    if (DbQuery(sqliteDb(), &ok).sql(sqlDeleteBind).vars(vars).executeOk()) {
        // Delete the Bind from Programs
        DbQuery(sqliteDb(), &ok).sql(sqlDeleteAppBind).vars(vars).executeOk();
    }

    endTransaction(ok);

    if (ok) {
        resetDriverBinds();

        emit bindRemoved(bindId);
    }

    return ok;
}

QString ConfBindManager::bindNameById(quint8 bindId)
{
    return m_bindNamesCache.nameById(bindId);
}

bool ConfBindManager::walkBinds(const std::function<walkBindsCallback> &func) const
{
    return DbQuery(sqliteDb()).sql(sqlSelectBinds).walkRows([&](const SqliteStmt &stmt) {
        Bind bind;
        fillBind(bind, stmt);

        return func(bind);
    });
}

const FORT_CONF_BINDS &ConfBindManager::driverBinds()
{
    checkDriverBindsLoaded();

    return m_driverBinds;
}

NetAdapter ConfBindManager::adapterByGuid(const QString &guid)
{
    checkDriverBindsLoaded();

    return NetAdapter::byGuid(m_adapters, guid);
}

QVector<NetAdapter> ConfBindManager::loadAdapters() const
{
    return NetAdapter::systemAdapters();
}

void ConfBindManager::onAddressesChanged()
{
    const FORT_CONF_BINDS oldBinds = driverBinds();

    resetDriverBinds();

    checkDriverBindsChanged(oldBinds);
}

void ConfBindManager::checkDriverBindsLoaded()
{
    if (m_driverBindsValid)
        return;

    loadDriverBinds();
    m_driverBindsValid = true;
}

void ConfBindManager::loadDriverBinds()
{
    FORT_CONF_BINDS binds = {};

    m_adapters.clear();

    walkBinds([&](const Bind &bind) {
        if (m_adapters.isEmpty()) {
            m_adapters = loadAdapters();
        }

        addDriverBind(binds, bind);
        return true;
    });

    m_driverBinds = binds;
}

void ConfBindManager::addDriverBind(FORT_CONF_BINDS &binds, const Bind &bind) const
{
    const quint32 idBit = fort_conf_bind_id_mask(bind.bindId);
    if (Q_UNLIKELY(idBit == 0))
        return; // skip an out of range Bind

    if (bind.bindUdp) {
        binds.udp_mask |= idBit;
    }

    const int index = bind.bindId - 1;
    const NetAdapter adapter = NetAdapter::byGuid(m_adapters, bind.adapterGuid);

    // Keep the address of the open connections while it's valid
    binds.ip4[index] = adapter.selectIp4(m_driverBinds.ip4[index]);
    binds.ip6[index] = adapter.selectIp6(m_driverBinds.ip6[index]);
}

void ConfBindManager::checkDriverBindsChanged(const FORT_CONF_BINDS &oldBinds)
{
    if (!isDriverBindsEqual(driverBinds(), oldBinds)) {
        emit driverBindsChanged();
    }
}

bool ConfBindManager::saveBind(Bind &bind, bool isNew)
{
    bool ok = true;

    beginWriteTransaction();

    if (isNew) {
        bind.bindId = DbQuery(sqliteDb(), &ok)
                              .sql(sqlSelectBindIds)
                              .vars({ ConfUtil::bindMaxCount() })
                              .getFreeId(/*maxId=*/ConfUtil::bindMaxCount());
    }

    if (ok) {
        const QVariantList vars = {
            bind.bindId,
            bind.bindUdp,
            bind.name,
            bind.adapterGuid,
            DateUtil::now(),
        };

        DbQuery(sqliteDb(), &ok).sql(isNew ? sqlInsertBind : sqlUpdateBind).vars(vars).executeOk();

        // The updated Bind may be deleted
        ok = ok && sqliteDb()->changes() != 0;
    }

    endTransaction(ok);

    return ok;
}

void ConfBindManager::fillBind(Bind &bind, const SqliteStmt &stmt)
{
    bind.bindId = stmt.columnInt(0);
    bind.bindUdp = stmt.columnBool(1);
    bind.name = stmt.columnText(2);
    bind.adapterGuid = stmt.columnText(3);
    bind.modTime = stmt.columnDateTime(4);
}
