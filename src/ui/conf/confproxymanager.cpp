#include "confproxymanager.h"

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <conf/proxy.h>
#include <fortglobal.h>
#include <util/conf/confutil.h>
#include <util/dateutil.h>

#include "confmanager.h"

namespace {

#define SELECT_PROXY_FIELDS                                                                        \
    "    t.proxy_id,"                                                                              \
    "    t.proxy_type,"                                                                            \
    "    t.proxy_locals,"                                                                          \
    "    t.proxy_udp,"                                                                             \
    "    t.name,"                                                                                  \
    "    t.notes,"                                                                                 \
    "    t.host,"                                                                                  \
    "    t.port,"                                                                                  \
    "    t.user_name,"                                                                             \
    "    t.mod_time,"                                                                              \
    "    t.password"

const char *const sqlSelectProxies = "SELECT" SELECT_PROXY_FIELDS "  FROM proxy t"
                                     "  ORDER BY t.proxy_id;";

const char *const sqlInsertProxy = "INSERT INTO proxy(proxy_id, proxy_type, proxy_locals,"
                                   "    proxy_udp, name, notes, host, port, user_name, password,"
                                   "    mod_time)"
                                   "  VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11);";

const char *const sqlUpdateProxy = "UPDATE proxy"
                                   "  SET proxy_type = ?2, proxy_locals = ?3, proxy_udp = ?4,"
                                   "    name = ?5, notes = ?6, host = ?7, port = ?8,"
                                   "    user_name = ?9, password = ?10, mod_time = ?11"
                                   "  WHERE proxy_id = ?1;";

const char *const sqlSelectProxyNameById = "SELECT name FROM proxy WHERE proxy_id = ?1;";

const char *const sqlSelectProxyPasswordById = "SELECT password FROM proxy WHERE proxy_id = ?1;";

const char *const sqlSelectProxyIds = "SELECT proxy_id FROM proxy"
                                      "  WHERE proxy_id <= ?1 ORDER BY proxy_id;";

const char *const sqlSelectProxyLocalsIds = "SELECT proxy_id FROM proxy WHERE proxy_locals = 1;";

const char *const sqlSelectProxyUdpIds = "SELECT proxy_id FROM proxy"
                                         "  WHERE proxy_udp = 1 AND proxy_type = ?1;";

const char *const sqlDeleteProxy = "DELETE FROM proxy WHERE proxy_id = ?1;";

const char *const sqlDeleteAppProxy = "UPDATE app SET proxy_id = NULL WHERE proxy_id = ?1;";

const char *const sqlUpdateProxyName = "UPDATE proxy SET name = ?2 WHERE proxy_id = ?1;";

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

    // The imported DB may reuse the ids
    connect(confManager, &ConfManager::imported, this, &ConfProxyManager::resetProxyMasks);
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
    const quint32 oldLocalsMask = proxyLocalsMask();
    const quint32 oldUdpMask = proxyUdpMask();

    const bool isNew = (proxy.proxyId == 0);

    if (!saveProxy(proxy, isNew))
        return false;

    resetProxyMasks();

    if (isNew) {
        emit proxyAdded();
    } else {
        emit proxyUpdated(proxy.proxyId);
    }

    if (proxyLocalsMask() != oldLocalsMask || proxyUdpMask() != oldUdpMask) {
        emit proxyMasksChanged();
    }

    return true;
}

bool ConfProxyManager::deleteProxy(quint8 proxyId)
{
    bool ok = false;

    beginWriteTransaction();

    const QVariantList vars = { proxyId };

    if (DbQuery(sqliteDb(), &ok).sql(sqlDeleteProxy).vars(vars).executeOk()) {
        // Delete the Proxy from Programs
        DbQuery(sqliteDb(), &ok).sql(sqlDeleteAppProxy).vars(vars).executeOk();
    }

    endTransaction(ok);

    if (ok) {
        resetProxyMasks();

        const bool defaultReset = resetDefaultProxy(proxyId);

        emit proxyRemoved(proxyId, defaultReset);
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

void ConfProxyManager::resetMissingDefaultProxy()
{
    const quint8 proxyId = Fort::conf().defaultProxyId();

    if (proxyId == 0 || !proxyNameById(proxyId).isEmpty())
        return;

    resetDefaultProxy(proxyId);
}

bool ConfProxyManager::walkProxies(const std::function<walkProxiesCallback> &func) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectProxies).prepare(stmt))
        return false;

    while (stmt.step() == SqliteStmt::StepRow) {
        Proxy proxy;
        fillProxy(proxy, stmt);
        proxy.password = stmt.columnText(10);

        if (!func(proxy))
            return false;
    }

    return true;
}

quint32 ConfProxyManager::proxyLocalsMask()
{
    checkProxyMasks();

    return m_proxyLocalsMask;
}

quint32 ConfProxyManager::proxyUdpMask()
{
    checkProxyMasks();

    return m_proxyUdpMask;
}

void ConfProxyManager::checkProxyMasks()
{
    if (m_proxyMasksValid)
        return;

    m_proxyLocalsMask = proxyIdsMask(sqlSelectProxyLocalsIds);
    m_proxyUdpMask = proxyIdsMask(sqlSelectProxyUdpIds, { ProxyTypeSocks5 });

    m_proxyMasksValid = true;
}

quint32 ConfProxyManager::proxyIdsMask(const char *sql, const QVariantList &vars) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sql).vars(vars).prepare(stmt))
        return 0;

    quint32 mask = 0;

    while (stmt.step() == SqliteStmt::StepRow) {
        const int proxyId = stmt.columnInt(0);

        if (Q_UNLIKELY(proxyId <= 0 || proxyId > ConfUtil::proxyMaxCount()))
            continue; // skip an out of range Proxy

        mask |= (quint32(1) << (proxyId - 1));
    }

    return mask;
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
            bool(proxy.proxyUdp),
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
    auto &conf = Fort::conf();

    if (conf.defaultProxyId() != proxyId)
        return false;

    // The Proxy's id can be reused
    conf.setDefaultProxyId(0);

    // Writes the driver's whole conf: the Apps' Proxy is changed
    return Fort::confManager()->saveFlags();
}

void ConfProxyManager::fillProxy(Proxy &proxy, const SqliteStmt &stmt)
{
    proxy.proxyId = stmt.columnInt(0);
    proxy.type = ProxyType(stmt.columnInt(1));
    proxy.proxyLocals = stmt.columnBool(2);
    proxy.proxyUdp = stmt.columnBool(3);
    proxy.name = stmt.columnText(4);
    proxy.notes = stmt.columnText(5);
    proxy.host = stmt.columnText(6);
    proxy.port = stmt.columnUInt(7);
    proxy.userName = stmt.columnText(8);
    proxy.modTime = stmt.columnDateTime(9);
}
