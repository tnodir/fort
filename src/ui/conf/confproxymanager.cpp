#include "confproxymanager.h"

#include <QLoggingCategory>

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <conf/proxy.h>
#include <fortglobal.h>
#include <util/conf/confutil.h>
#include <util/cryptutil.h>
#include <util/dateutil.h>

#include "confmanager.h"

namespace {

const QLoggingCategory LC("confProxy");

#define SELECT_PROXY_FIELDS                                                                        \
    "    t.proxy_id,"                                                                              \
    "    t.proxy_type,"                                                                            \
    "    t.proxy_locals,"                                                                          \
    "    t.remote_dns,"                                                                            \
    "    t.name,"                                                                                  \
    "    t.notes,"                                                                                 \
    "    t.host,"                                                                                  \
    "    t.port,"                                                                                  \
    "    t.user_name,"                                                                             \
    "    t.password,"                                                                              \
    "    t.mod_time"

const char *const sqlSelectProxies = "SELECT" SELECT_PROXY_FIELDS "  FROM proxy t"
                                     "  ORDER BY t.proxy_id;";

const char *const sqlInsertProxy = "INSERT INTO proxy(proxy_id, proxy_type, proxy_locals,"
                                   "    remote_dns, name, notes, host, port, user_name, password,"
                                   "    mod_time)"
                                   "  VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11);";

const char *const sqlUpdateProxy = "UPDATE proxy"
                                   "  SET proxy_type = ?2, proxy_locals = ?3, remote_dns = ?4,"
                                   "    name = ?5, notes = ?6, host = ?7, port = ?8,"
                                   "    user_name = ?9, password = ?10, mod_time = ?11"
                                   "  WHERE proxy_id = ?1;";

const char *const sqlSelectProxyNameById = "SELECT name FROM proxy WHERE proxy_id = ?1;";

const char *const sqlSelectProxyPasswordById = "SELECT password FROM proxy WHERE proxy_id = ?1;";

const char *const sqlSelectProxyIds = "SELECT proxy_id FROM proxy"
                                      "  WHERE proxy_id <= ?1 ORDER BY proxy_id;";

const char *const sqlSelectProxyLocalsIds = "SELECT proxy_id FROM proxy WHERE proxy_locals = 1;";

const char *const sqlDeleteProxy = "DELETE FROM proxy WHERE proxy_id = ?1;";

const char *const sqlDeleteAppProxy = "UPDATE app SET proxy_id = NULL WHERE proxy_id = ?1;";

const char *const sqlUpdateProxyName = "UPDATE proxy SET name = ?2 WHERE proxy_id = ?1;";

bool encryptPassword(const QString &password, QVariant &v)
{
    if (password.isEmpty()) {
        v = {};
        return true;
    }

    QByteArray data;
    if (!CryptUtil::protectData(password.toUtf8(), data)) {
        qCWarning(LC) << "Password encryption error";
        return false;
    }

    v = data;
    return true;
}

QString decryptPassword(const QByteArray &data)
{
    if (data.isEmpty())
        return {};

    QByteArray password;
    if (!CryptUtil::unprotectData(data, password)) {
        qCWarning(LC) << "Password decryption error";
    }

    return QString::fromUtf8(password);
}

}

ConfProxyManager::ConfProxyManager(QObject *parent) : ConfManagerBase(parent)
{
    setupProxyNamesCache();
}

void ConfProxyManager::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();

    // The imported DB may reuse the ids
    connect(confManager, &ConfManager::imported, this, &ConfProxyManager::clearProxyNamesCache);
}

QString ConfProxyManager::proxyNameById(quint8 proxyId)
{
    if (proxyId == 0)
        return {};

    QString name = m_proxyNamesCache.value(proxyId);

    if (name.isEmpty()) {
        name = DbQuery(sqliteDb())
                       .sql(sqlSelectProxyNameById)
                       .vars({ proxyId })
                       .execute()
                       .toString();

        m_proxyNamesCache.insert(proxyId, name);
    }

    return name;
}

QString ConfProxyManager::proxyPasswordById(quint8 proxyId) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectProxyPasswordById).vars({ proxyId }).prepareRow(stmt))
        return {};

    return decryptPassword(stmt.columnBlob(0));
}

bool ConfProxyManager::addOrUpdateProxy(Proxy &proxy)
{
    const quint32 oldLocalsMask = proxyLocalsMask();

    const bool isNew = (proxy.proxyId == 0);

    if (!saveProxy(proxy, isNew))
        return false;

    if (isNew) {
        emit proxyAdded();
    } else {
        emit proxyUpdated();
    }

    if (proxyLocalsMask() != oldLocalsMask) {
        emit proxyLocalsMaskChanged();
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
        emit proxyRemoved(proxyId);
    }

    return ok;
}

bool ConfProxyManager::updateProxyName(quint8 proxyId, const QString &name)
{
    if (!executeWrite(sqlUpdateProxyName, { proxyId, name }))
        return false;

    emit proxyUpdated();

    return true;
}

bool ConfProxyManager::walkProxies(const std::function<walkProxiesCallback> &func) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectProxies).prepare(stmt))
        return false;

    while (stmt.step() == SqliteStmt::StepRow) {
        Proxy proxy;
        fillProxy(proxy, stmt);

        if (!func(proxy))
            return false;
    }

    return true;
}

quint32 ConfProxyManager::proxyLocalsMask() const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectProxyLocalsIds).prepare(stmt))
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
    connect(this, &ConfProxyManager::proxyRemoved, this, &ConfProxyManager::clearProxyNamesCache);
    connect(this, &ConfProxyManager::proxyUpdated, this, &ConfProxyManager::clearProxyNamesCache);
}

void ConfProxyManager::clearProxyNamesCache()
{
    m_proxyNamesCache.clear();
}

bool ConfProxyManager::saveProxy(Proxy &proxy, bool isNew)
{
    QVariant password;
    if (!encryptPassword(proxy.password, password))
        return false;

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
            bool(proxy.remoteDns),
            proxy.name,
            proxy.notes,
            proxy.host,
            proxy.port,
            DbVar::nullable(proxy.userName),
            password,
            DateUtil::now(),
        };

        DbQuery(sqliteDb(), &ok)
                .sql(isNew ? sqlInsertProxy : sqlUpdateProxy)
                .vars(vars)
                .executeOk();
    }

    endTransaction(ok);

    return ok;
}

void ConfProxyManager::fillProxy(Proxy &proxy, const SqliteStmt &stmt)
{
    proxy.proxyId = stmt.columnInt(0);
    proxy.type = ProxyType(stmt.columnInt(1));
    proxy.proxyLocals = stmt.columnBool(2);
    proxy.remoteDns = stmt.columnBool(3);
    proxy.name = stmt.columnText(4);
    proxy.notes = stmt.columnText(5);
    proxy.host = stmt.columnText(6);
    proxy.port = stmt.columnUInt(7);
    proxy.userName = stmt.columnText(8);
    proxy.password = decryptPassword(stmt.columnBlob(9));
    proxy.modTime = stmt.columnDateTime(10);
}
