#include "confproxymanager.h"

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <conf/proxy.h>
#include <fortglobal.h>
#include <proxy/proxyserver.h>
#include <util/conf/confutil.h>
#include <util/dateutil.h>

#include "confmanager.h"
#include "confzonemanager.h"

namespace {

#define SELECT_PROXY_FIELDS                                                                        \
    "    t.proxy_id,"                                                                              \
    "    t.proxy_type,"                                                                            \
    "    t.proxy_locals,"                                                                          \
    "    t.filter_localhost,"                                                                      \
    "    t.proxy_ipv6,"                                                                            \
    "    t.proxy_udp,"                                                                             \
    "    t.proxy_dns,"                                                                             \
    "    t.accept_zones,"                                                                          \
    "    t.reject_zones,"                                                                          \
    "    t.name,"                                                                                  \
    "    t.notes,"                                                                                 \
    "    t.host,"                                                                                  \
    "    t.port,"                                                                                  \
    "    t.user_name,"                                                                             \
    "    t.mod_time,"                                                                              \
    "    t.password"

const char *const sqlSelectProxies = "SELECT" SELECT_PROXY_FIELDS "  FROM proxy t"
                                     "  ORDER BY t.proxy_id;";

const char *const sqlSelectProxyById = "SELECT" SELECT_PROXY_FIELDS "  FROM proxy t"
                                       "  WHERE t.proxy_id = ?1;";

const char *const sqlInsertProxy =
        "INSERT INTO proxy(proxy_id, proxy_type, proxy_locals, filter_localhost, proxy_ipv6,"
        "    proxy_udp, proxy_dns, accept_zones, reject_zones, name, notes, host, port,"
        "    user_name, password, mod_time)"
        "  VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16);";

const char *const sqlUpdateProxy = "UPDATE proxy"
                                   "  SET proxy_type = ?2, proxy_locals = ?3,"
                                   "    filter_localhost = ?4, proxy_ipv6 = ?5,"
                                   "    proxy_udp = ?6, proxy_dns = ?7,"
                                   "    accept_zones = ?8, reject_zones = ?9,"
                                   "    name = ?10, notes = ?11, host = ?12, port = ?13,"
                                   "    user_name = ?14, password = ?15, mod_time = ?16"
                                   "  WHERE proxy_id = ?1;";

const char *const sqlSelectProxyNameById = "SELECT name FROM proxy WHERE proxy_id = ?1;";

const char *const sqlSelectProxyPasswordById = "SELECT password FROM proxy WHERE proxy_id = ?1;";

const char *const sqlSelectProxyIds = "SELECT proxy_id FROM proxy"
                                      "  WHERE proxy_id <= ?1 ORDER BY proxy_id;";

const char *const sqlSelectProxyMasks = "SELECT proxy_id, proxy_type, proxy_locals,"
                                        "    filter_localhost, proxy_ipv6, proxy_udp, proxy_dns,"
                                        "    accept_zones, reject_zones"
                                        "  FROM proxy;";

const char *const sqlDeleteProxy = "DELETE FROM proxy WHERE proxy_id = ?1;";

const char *const sqlDeleteAppProxy = "UPDATE app SET proxy_id = NULL WHERE proxy_id = ?1;";

const char *const sqlDeleteScenarioProxy =
        "UPDATE scenario SET proxy_id = NULL WHERE proxy_id = ?1;";

const char *const sqlUpdateProxyName = "UPDATE proxy SET name = ?2 WHERE proxy_id = ?1;";

// From sqlSelectProxyMasks' row
void addProxyMasks(FORT_CONF_PROXIES &masks, quint32 &dnsMask, const SqliteStmt &stmt, int proxyId)
{
    const quint32 idBit = ProxyServer::idBit(proxyId);

    if (stmt.columnBool(2)) {
        masks.locals_mask |= idBit;
    }

    if (stmt.columnBool(3)) {
        masks.loopback_mask |= idBit;
    }

    if (stmt.columnBool(4)) {
        masks.ipv6_mask |= idBit;
    }

    // Of the SOCKS5 Proxies only
    if (stmt.columnBool(5) && ProxyType(stmt.columnInt(1)) == ProxyTypeSocks5) {
        masks.udp_mask |= idBit;
    }

    if (stmt.columnBool(6)) {
        dnsMask |= idBit;
    }

    FORT_CONF_RULE_ZONES &zones = masks.zones[proxyId - 1];
    zones.accept_mask = stmt.columnUInt(7);
    zones.reject_mask = stmt.columnUInt(8);
}

bool isProxyMasksEqual(const FORT_CONF_PROXIES &a, const FORT_CONF_PROXIES &b)
{
    // Of the values without the tail padding
    constexpr size_t valuesSize =
            offsetof(FORT_CONF_PROXIES, zones) + sizeof(FORT_CONF_PROXIES::zones);

    return memcmp(&a, &b, valuesSize) == 0;
}

}

ConfProxyManager::ConfProxyManager(QObject *parent) :
    ConfManagerBase(parent), m_proxyNamesCache(sqlSelectProxyNameById)
{
    setupProxyNamesCache();
}

void ConfProxyManager::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();

    m_proxyNamesCache.setUp();

    connect(confManager, &ConfManager::imported, this, &ConfProxyManager::onImported);

    // deleteZone() clears the Zone from the Proxies in the DB: re-read their masks before
    // FortManager's later connection writes the whole conf
    connect(Fort::dependency<ConfZoneManager>(), &ConfZoneManager::zoneRemoved, this,
            &ConfProxyManager::resetProxyMasks);
}

QString ConfProxyManager::proxyNameById(quint8 proxyId)
{
    return m_proxyNamesCache.nameById(proxyId);
}

QString ConfProxyManager::proxyPasswordById(quint8 proxyId) const
{
    return DbQuery(sqliteDb())
            .sql(sqlSelectProxyPasswordById)
            .vars({ proxyId })
            .execute()
            .toString();
}

bool ConfProxyManager::addOrUpdateProxy(Proxy &proxy)
{
    const FORT_CONF_PROXIES oldMasks = proxyMasks();
    const quint32 oldDnsMask = proxyDnsMask();

    const bool isNew = (proxy.proxyId == 0);

    if (!saveProxy(proxy, isNew))
        return false;

    resetProxyMasks();

    if (isNew) {
        emit proxyAdded();
    } else {
        emit proxyUpdated(proxy.proxyId);
    }

    if (!isProxyMasksEqual(proxyMasks(), oldMasks)) {
        emit proxyMasksChanged();
    }

    checkProxyDnsMaskChanged(oldDnsMask);

    return true;
}

bool ConfProxyManager::deleteProxy(quint8 proxyId)
{
    const quint32 oldDnsMask = proxyDnsMask();

    bool ok = false;

    beginWriteTransaction();

    const QVariantList vars = { proxyId };

    if (DbQuery(sqliteDb(), &ok).sql(sqlDeleteProxy).vars(vars).executeOk()) {
        // Delete the Proxy from Programs and Scenarios
        ok = DbQuery(sqliteDb()).sql(sqlDeleteAppProxy).vars(vars).executeOk()
                && DbQuery(sqliteDb()).sql(sqlDeleteScenarioProxy).vars(vars).executeOk();
    }

    endTransaction(ok);

    if (ok) {
        resetProxyMasks();

        const bool defaultReset = resetDefaultProxy(proxyId);

        emit proxyRemoved(proxyId, defaultReset);

        checkProxyDnsMaskChanged(oldDnsMask);
    }

    return ok;
}

bool ConfProxyManager::updateProxyName(quint8 proxyId, const QString &name)
{
    if (!executeWrite(sqlUpdateProxyName, { proxyId, name }))
        return false;

    emit proxyRenamed();

    return true;
}

bool ConfProxyManager::setDefaultProxy(const DefaultProxy &defaultProxy)
{
    Fort::conf().setDefaultProxy(defaultProxy);

    // Writes the driver's whole conf: the Apps' Proxy is changed
    return Fort::confManager()->saveFlags();
}

void ConfProxyManager::resetMissingDefaultProxy()
{
    const quint8 proxyId = Fort::conf().defaultProxy().proxyId;

    if (proxyId == 0 || !proxyNameById(proxyId).isEmpty())
        return;

    resetDefaultProxy(proxyId);
}

bool ConfProxyManager::walkProxies(const std::function<walkProxiesCallback> &func) const
{
    return DbQuery(sqliteDb()).sql(sqlSelectProxies).walkRows([&](const SqliteStmt &stmt) {
        Proxy proxy;
        fillProxy(proxy, stmt);
        proxy.password = stmt.columnText(15);

        return func(proxy);
    });
}

bool ConfProxyManager::loadProxyById(Proxy &proxy, int proxyId) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectProxyById).vars({ proxyId }).prepareRow(stmt))
        return false;

    fillProxy(proxy, stmt);

    return true;
}

const FORT_CONF_PROXIES &ConfProxyManager::proxyMasks()
{
    checkProxyMasksLoaded();

    return m_proxyMasks;
}

quint32 ConfProxyManager::proxyDnsMask()
{
    checkProxyMasksLoaded();

    return m_proxyDnsMask;
}

// The imported DB may reuse the ids
void ConfProxyManager::onImported()
{
    resetProxyMasks();

    emit proxyDnsMaskChanged();
}

void ConfProxyManager::checkProxyMasksLoaded()
{
    if (m_proxyMasksValid)
        return;

    loadProxyMasks();
    m_proxyMasksValid = true;
}

void ConfProxyManager::loadProxyMasks()
{
    m_proxyMasks = {};
    m_proxyDnsMask = 0;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectProxyMasks).prepare(stmt))
        return;

    while (stmt.step() == SqliteStmt::StepRow) {
        const int proxyId = stmt.columnInt(0);

        if (Q_UNLIKELY(proxyId <= 0 || proxyId > ConfUtil::proxyMaxCount()))
            continue; // skip an out of range Proxy

        addProxyMasks(m_proxyMasks, m_proxyDnsMask, stmt, proxyId);
    }
}

void ConfProxyManager::setupProxyNamesCache()
{
    auto cache = &m_proxyNamesCache;

    // A cached missing Proxy's id may be reused
    connect(this, &ConfProxyManager::proxyAdded, cache, &ConfNamesCache::clear);
    connect(this, &ConfProxyManager::proxyRemoved, cache, &ConfNamesCache::clear);
    connect(this, &ConfProxyManager::proxyUpdated, cache, &ConfNamesCache::clear);
    connect(this, &ConfProxyManager::proxyRenamed, cache, &ConfNamesCache::clear);
}

bool ConfProxyManager::saveProxy(Proxy &proxy, bool isNew)
{
    bool ok = true;

    beginWriteTransaction();

    if (isNew) {
        proxy.proxyId = DbQuery(sqliteDb(), &ok)
                                .sql(sqlSelectProxyIds)
                                .vars({ ConfUtil::proxyMaxCount() })
                                .getFreeId(/*maxId=*/ConfUtil::proxyMaxCount());
    }

    if (ok) {
        const QVariantList vars = {
            proxy.proxyId,
            proxy.type,
            bool(proxy.proxyLocals),
            bool(proxy.filterLocalhost),
            bool(proxy.proxyIPv6),
            bool(proxy.proxyUdp),
            bool(proxy.proxyDns),
            proxy.zones.accept_mask,
            proxy.zones.reject_mask,
            proxy.name,
            proxy.notes,
            proxy.host,
            proxy.port,
            DbVar::nullable(proxy.userName),
            DbVar::nullable(proxy.password),
            DateUtil::now(),
        };

        DbQuery(sqliteDb(), &ok)
                .sql(isNew ? sqlInsertProxy : sqlUpdateProxy)
                .vars(vars)
                .executeOk();

        // The updated Proxy may be deleted
        ok = ok && sqliteDb()->changes() != 0;
    }

    endTransaction(ok);

    return ok;
}

bool ConfProxyManager::resetDefaultProxy(quint8 proxyId)
{
    DefaultProxy defaultProxy = Fort::conf().defaultProxy();

    if (defaultProxy.proxyId != proxyId)
        return false;

    // The Proxy's id can be reused
    defaultProxy.proxyId = 0;

    return setDefaultProxy(defaultProxy);
}

void ConfProxyManager::checkProxyDnsMaskChanged(quint32 oldDnsMask)
{
    if (proxyDnsMask() != oldDnsMask) {
        emit proxyDnsMaskChanged();
    }
}

void ConfProxyManager::fillProxy(Proxy &proxy, const SqliteStmt &stmt)
{
    proxy.proxyId = stmt.columnInt(0);
    proxy.type = ProxyType(stmt.columnInt(1));
    proxy.proxyLocals = stmt.columnBool(2);
    proxy.filterLocalhost = stmt.columnBool(3);
    proxy.proxyIPv6 = stmt.columnBool(4);
    proxy.proxyUdp = stmt.columnBool(5);
    proxy.proxyDns = stmt.columnBool(6);
    proxy.zones.accept_mask = stmt.columnUInt(7);
    proxy.zones.reject_mask = stmt.columnUInt(8);
    proxy.name = stmt.columnText(9);
    proxy.notes = stmt.columnText(10);
    proxy.host = stmt.columnText(11);
    proxy.port = stmt.columnUInt(12);
    proxy.userName = stmt.columnText(13);
    proxy.modTime = stmt.columnDateTime(14);
}
