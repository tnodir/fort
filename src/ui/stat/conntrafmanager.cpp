#include "conntrafmanager.h"

#include <QLoggingCategory>

#include <algorithm>
#include <utility>

#define WIN32_LEAN_AND_MEAN
#include <ws2tcpip.h>

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitestmt.h>

#include <conf/confmanager.h>
#include <conf/inioptions.h>
#include <fortglobal.h>
#include <log/logentryflowclosed.h>
#include <log/logentryflowtraf.h>
#include <log/logentrystattraf.h>
#include <util/dateutil.h>
#include <util/fileutil.h>
#include <util/net/netdbutil.h>
#include <util/net/netformatutil.h>
#include <util/net/tcptable.h>
#include <util/osutil.h>

#include "conntrafsql.h"

namespace {

const QLoggingCategory LC("connTraf");

inline constexpr int DATABASE_USER_VERSION = 1;

inline constexpr int flushMsecs = 60 * 1000;
inline constexpr int changedMsecs = 500;

inline constexpr qint64 hostWaitMsecs = 5 * 1000;

// The closed flows are kept while the DB can't be written
inline constexpr int maxUnwrittenClosedFlows = 10000;

// By a flush, not to block the thread
inline constexpr int maxDeleteConns = 50000;
inline constexpr int maxDeleteHours = 24;

// The program of an inherited connection is of the inherited process
quint32 ownConfAppId(const LogEntryConn &conn)
{
    return conn.inherited() ? 0 : conn.appId();
}

QString hostName(const LogEntryConn &conn)
{
    const QString &host = conn.remoteHost();

    return host.isEmpty() ? NetFormatUtil::ipToText(conn.remoteIp(), conn.isIPv6()) : host;
}

QVariantList insertConnVars(const ConnTrafFlow &flow, qint64 appId, qint64 inheritAppId)
{
    const LogEntryConn &conn = flow.conn;
    const bool isIPv6 = conn.isIPv6();

    return {
        appId,
        conn.connTime(),
        conn.pid(),
        conn.reason(),
        conn.terminated(),
        conn.inherited(),
        conn.injected(),
        conn.proxyRelay(),
        DbVar::nullable(conn.proxyId()),
        DbVar::nullable(inheritAppId),
        conn.inbound(),
        conn.localNet(),
        conn.ipProto(),
        conn.localPort(),
        conn.remotePort(),
        NetDbUtil::ip4Var(conn.localIp(), isIPv6),
        NetDbUtil::ip4Var(conn.remoteIp(), isIPv6),
        NetDbUtil::ip6Var(conn.localIp(), isIPv6),
        NetDbUtil::ip6Var(conn.remoteIp(), isIPv6),
        DbVar::nullable(conn.remoteHost()),
        DbVar::nullable(conn.country()),
        DbVar::nullable(conn.zoneId()),
        DbVar::nullable(conn.ruleId()),
        flow.endTime,
        flow.bytes.inBytes,
        flow.bytes.outBytes,
    };
}

QVariantList updateConnVars(const ConnTrafFlow &flow, qint64 connId, qint64 inheritAppId)
{
    const LogEntryConn &conn = flow.conn;

    return {
        connId,
        conn.reason(),
        conn.terminated(),
        conn.inherited(),
        DbVar::nullable(inheritAppId),
        DbVar::nullable(conn.remoteHost()),
        DbVar::nullable(conn.zoneId()),
        DbVar::nullable(conn.ruleId()),
        flow.endTime,
        flow.bytes.inBytes,
        flow.bytes.outBytes,
    };
}

// By the row of sqlSelectConnFlows
LogEntryConn columnConn(const SqliteStmt &stmt)
{
    const bool isIPv6 = NetDbUtil::columnIsIPv6(stmt, 7);

    LogEntryConn conn;
    conn.setConnTime(stmt.columnInt64(2));
    conn.setPid(quint32(stmt.columnInt64(3)));
    conn.setIsIPv6(isIPv6);
    conn.setIpProto(quint8(stmt.columnInt(4)));
    conn.setLocalPort(quint16(stmt.columnInt(5)));
    conn.setRemotePort(quint16(stmt.columnInt(6)));
    conn.setLocalIp(NetDbUtil::columnIp(stmt, 7, 9, isIPv6));
    conn.setRemoteIp(NetDbUtil::columnIp(stmt, 8, 10, isIPv6));
    return conn;
}

// The addresses of a connection of any protocol
TcpConn connAddresses(const LogEntryConn &entry)
{
    TcpConn conn(entry.isIPv6());
    conn.setLocal(entry.localIp(), entry.localPort());
    conn.setRemote(entry.remoteIp(), entry.remotePort());
    return conn;
}

bool isSameConn(const LogEntryConn &a, const LogEntryConn &b)
{
    return a.pid() == b.pid() && a.ipProto() == b.ipProto() && connAddresses(a) == connAddresses(b);
}

// The connection is logged again: its reason may be changed
void updateFlowConn(ConnTrafFlow &flow, const LogEntryConn &entry)
{
    const LogEntryConn oldConn = flow.conn;

    flow.setConn(entry);
    flow.conn.setConnTime(oldConn.connTime());

    if (entry.remoteHost().isEmpty()) {
        flow.conn.setRemoteHost(oldConn.remoteHost());
        flow.conn.setRemoteHostOfProcess(oldConn.remoteHostOfProcess());
    }

    flow.closed = false;
    flow.edited = true;
}

void updateFlowHost(ConnTrafFlow &flow, const ProcessIpKey &key, const QString &name)
{
    LogEntryConn &conn = flow.conn;

    if (conn.remoteHostOfProcess() || !(conn.remoteIpKey() == key))
        return;

    conn.setRemoteHost(name);
    conn.setRemoteHostOfProcess(true);

    flow.edited = true;
}

}

ConnTrafManager::ConnTrafManager(const QString &filePath, QObject *parent, quint32 openFlags) :
    QObject(parent),
    m_sqliteDb(new SqliteDb(filePath, openFlags)),
    m_ids(m_sqliteDb.data()),
    m_hostWaits(hostWaitMsecs),
    m_changedTimer(changedMsecs)
{
    connect(&m_flushTimer, &QTimer::timeout, this, &ConnTrafManager::flush);
    connect(&m_changedTimer, &QTimer::timeout, this, &ConnTrafManager::historyChanged);
}

void ConnTrafManager::emitHistoryChanged()
{
    m_changedTimer.startTrigger();
}

void ConnTrafManager::setUp()
{
    connect(Fort::dependency<ConfManager>(), &ConfManager::iniChanged, this,
            &ConnTrafManager::setupByConfIni);

    setupByConfIni();
}

void ConnTrafManager::tearDown()
{
    m_flushTimer.stop();

    // The live flows' rows are continued after the restart
    writeFlows(/*withYoung=*/true);
}

void ConnTrafManager::setupByConfIni()
{
    m_logLocalNet = Fort::ini().histLocalNet();
    m_deletedHour = 0; // the limits may be changed

    setupHistory();
}

void ConnTrafManager::setupHistory()
{
    const bool enabled = Fort::ini().histEnabled();

    // The disabled history is cleared by the limits too
    if (enabled || FileUtil::fileExists(sqliteDb()->filePath())) {
        setupDb();
    }

    const bool isDbOpened = sqliteDb()->isOpened();

    setEnabled(enabled && isDbOpened);

    // A failed opening is tried again, while the history is enabled
    setFlushTimerActive(enabled || isDbOpened);
}

void ConnTrafManager::setEnabled(bool enabled)
{
    m_enabled = enabled;

    if (!enabled) {
        closeAllFlows();
    }
}

void ConnTrafManager::setFlushTimerActive(bool active)
{
    if (active == m_flushTimer.isActive())
        return;

    if (active) {
        m_flushTimer.start(flushMsecs);
    } else {
        m_flushTimer.stop();
    }
}

void ConnTrafManager::setupDb()
{
    if (sqliteDb()->isOpened() || !openDb())
        return;

    restoreOpenConns();
}

bool ConnTrafManager::openDb()
{
    SqliteDb::MigrateOptions opt = {
        .sqlDir = ":/stat/migrations/conn_traf",
        .version = DATABASE_USER_VERSION,
        .recreate = true,
    };

    sqliteDb()->close();

    return sqliteDb()->openAndMigrate(opt);
}

// The flows' ids restart by the reboot: the older rows stay with their last traffic's time
void ConnTrafManager::restoreOpenConns()
{
    const qint64 bootTime = OsUtil::bootTime().toSecsSinceEpoch();

    if (!executeWrite(ConnTrafSql::sqlDeleteOldConnFlows, { bootTime }))
        return;

    DbQuery(sqliteDb()).sql(ConnTrafSql::sqlSelectConnFlows).walkRows([&](const SqliteStmt &stmt) {
        m_openConns.insert(
                stmt.columnUInt64(0), { .connId = stmt.columnInt64(1), .conn = columnConn(stmt) });
        return true;
    });
}

bool ConnTrafManager::readTcpConns(QSet<TcpConn> &conns) const
{
    return TcpTable::readConns(conns);
}

bool ConnTrafManager::canLogConn(const LogEntryConn &entry) const
{
    if (!m_enabled || entry.loopback())
        return false;

    // Its traffic is counted by the relay's flow, logged under the same program
    if (entry.proxied())
        return false;

    return !entry.localNet() || m_logLocalNet;
}

void ConnTrafManager::logConn(const LogEntryConn &entry)
{
    closeReusedFlow(entry);

    if (!canLogConn(entry))
        return;

    updateTrafHour(entry.connTime());

    const quint64 flowId = entry.flowId();

    const auto it = m_flows.find(flowId);
    if (it != m_flows.end()) {
        updateFlowConn(*it, entry);
    } else {
        ConnTrafFlow flow;
        flow.edited = true;
        flow.endTime = entry.connTime();
        flow.setConn(entry);

        continueOpenConn(flow);

        m_flows.insert(flowId, flow);
    }

    waitConnHost(entry);
}

// Another connection, maybe not for the history, may get the id of the closed flow before its
// write, or of an opened one, whose FLOW_CLOSED is lost
void ConnTrafManager::closeReusedFlow(const LogEntryConn &entry)
{
    const quint64 flowId = entry.flowId();

    const auto openIt = m_openConns.constFind(flowId);
    if (openIt != m_openConns.cend() && !isSameConn(openIt->conn, entry)) {
        closeOpenConn(*openIt, /*unixTime=*/0);
        m_openConns.erase(openIt);
    }

    const auto it = m_flows.find(flowId);
    if (it == m_flows.end() || isSameConn(it->conn, entry))
        return;

    it->closed = true;

    if (it->isEdited()) {
        m_replacedFlows.append(*it);
    }

    m_flows.erase(it);
}

void ConnTrafManager::waitConnHost(const LogEntryConn &entry)
{
    if (!entry.remoteHostOfProcess()) {
        m_hostWaits.insert(entry.remoteIpKey(), true, QDeadlineTimer(hostWaitMsecs));
    }
}

void ConnTrafManager::updateConnHost(const ProcessIpKey &key, const QString &name)
{
    if (name.isEmpty() || !m_hostWaits.take(key).has_value())
        return;

    for (ConnTrafFlow &flow : m_replacedFlows) {
        updateFlowHost(flow, key, name);
    }

    for (ConnTrafFlow &flow : m_flows) {
        updateFlowHost(flow, key, name);
    }
}

void ConnTrafManager::logFlowTraf(const LogEntryFlowTraf &entry, qint64 unixTime)
{
    const int flowCount = entry.flowCount();
    if (flowCount == 0 || m_flows.isEmpty())
        return;

    updateTrafHour(unixTime);

    for (int i = 0; i < flowCount; ++i) {
        const FORT_FLOW_STAT flowStat = entry.flowStat(i);
        const FORT_TRAF &traf = flowStat.traf;

        addFlowTraf(flowStat.flow_id, { traf.in_bytes, traf.out_bytes }, unixTime);
    }
}

void ConnTrafManager::addFlowTraf(quint64 flowId, const TrafBytes &bytes, qint64 unixTime)
{
    // The flow isn't for the history or its CONN isn't logged yet
    const auto it = m_flows.find(flowId);
    if (it == m_flows.end())
        return;

    it->addTraf(bytes, unixTime);
}

void ConnTrafManager::logFlowClosed(const LogEntryFlowClosed &entry, qint64 unixTime)
{
    if (!m_enabled)
        return;

    updateTrafHour(unixTime);

    const auto it = m_flows.find(entry.flowId());
    if (it == m_flows.end()) {
        closeOpenConn(m_openConns.take(entry.flowId()), unixTime);
        return;
    }

    // The bytes since the driver's last tick
    it->addTraf({ entry.inBytes(), entry.outBytes() }, unixTime);
    it->closed = true;
}

// The previous run's flow is logged again with the time of this logging
void ConnTrafManager::continueOpenConn(ConnTrafFlow &flow)
{
    const auto it = m_openConns.constFind(flow.conn.flowId());
    if (it == m_openConns.cend())
        return;

    flow.cleared = (it->connId == 0);
    flow.connId = it->connId;
    flow.conn.setConnTime(it->conn.connTime());

    m_openConns.erase(it);
}

// The previous run's flow wasn't logged again: no traffic since the service's restart
void ConnTrafManager::closeOpenConn(const OpenConn &openConn, qint64 unixTime)
{
    if (openConn.connId != 0) {
        m_closedConns.insert(openConn.connId, unixTime);
    }
}

// The previous run's connections closed while the service was stopped: their FLOW_CLOSED are lost.
// The driver logs an opened one again by its next traffic only
void ConnTrafManager::closeLostConns()
{
    if (m_openConns.isEmpty())
        return;

    // The system closes an idle flow of the other protocols in about a minute
    const bool isIdleTimeout = std::exchange(m_openConnsAged, true);

    // After an error the TCP ones are checked by the next flush
    QSet<TcpConn> tcpConns;
    const bool isTcpRead = readTcpConns(tcpConns);

    m_openConns.removeIf([&](const QHash<quint64, OpenConn>::iterator &it) {
        const LogEntryConn &conn = it->conn;
        const bool isTcp = (conn.ipProto() == IPPROTO_TCP);
        const bool isLost =
                isTcp ? (isTcpRead && !tcpConns.contains(connAddresses(conn))) : isIdleTimeout;

        if (isLost) {
            closeOpenConn(*it, /*unixTime=*/0);
        }
        return isLost;
    });
}

void ConnTrafManager::logStatTraf(const LogEntryStatTraf &entry)
{
    if (m_flows.isEmpty())
        return;

    const int procCount = entry.procCount();

    for (int i = 0; i < procCount; ++i) {
        const LogEntryStatTraf::ProcTraf procTraf = entry.procTraf(i);

        // The process's flows are closed: their FLOW_CLOSED may be lost by the log's overflow
        if (procTraf.inactive) {
            closeProcFlows(procTraf.pid);
        }
    }
}

// The flows are removed by their write: a later FLOW_CLOSED still adds its bytes till then
void ConnTrafManager::closeProcFlows(quint32 pid)
{
    for (ConnTrafFlow &flow : m_flows) {
        if (flow.conn.pid() == pid) {
            flow.closed = true;
        }
    }
}

// The history is disabled: the flows' further traffic isn't known
void ConnTrafManager::closeAllFlows()
{
    if (m_flows.isEmpty() && m_openConns.isEmpty())
        return;

    writeFlows(/*withYoung=*/true);

    m_replacedFlows.clear();
    m_flows.clear();
    m_openConns.clear();

    executeWrite(ConnTrafSql::sqlDeleteAllConnFlows, {});
}

void ConnTrafManager::updateTrafHour(qint64 unixTime)
{
    const qint32 trafHour = DateUtil::getUnixHour(unixTime);
    if (m_trafHour == trafHour)
        return;

    // The unwritten traffic is of the previous hour
    writeFlows(/*withYoung=*/true);

    m_trafHour = trafHour;
}

void ConnTrafManager::flush()
{
    if (!sqliteDb()->isOpened()) {
        setupHistory();
        return;
    }

    closeLostConns();

    writeFlows(/*withYoung=*/false);

    deleteOldRows();
}

bool ConnTrafManager::writeFlows(bool withYoung)
{
    QList<FlowWrite> writes = takeFlowWrites(withYoung);

    if (writes.isEmpty() && m_closedConns.isEmpty())
        return true;

    bool ok = beginWriteTransaction();
    if (ok) {
        ok = doWriteFlows(writes);
        endTransaction(ok);
    }

    if (ok) {
        finishFlowWrites(writes);
        emitHistoryChanged();
    } else {
        qCWarning(LC) << "Write error:" << sqliteDb()->errorMessage();

        m_ids.clear();
        limitClosedFlows();
    }

    return ok;
}

QList<ConnTrafManager::FlowWrite> ConnTrafManager::takeFlowWrites(bool withYoung)
{
    // The cleared ones without a further traffic
    m_flows.removeIf([](const QHash<quint64, ConnTrafFlow>::iterator &it) {
        return it->closed && !it->isEdited();
    });

    QList<FlowWrite> writes;

    for (ConnTrafFlow &flow : m_replacedFlows) {
        writes.append({ .connId = flow.connId, .flow = &flow });
    }

    for (ConnTrafFlow &flow : m_flows) {
        if (flow.isWritable(withYoung)) {
            writes.append({ .connId = flow.connId, .flow = &flow });
        }

        flow.aged = true;
    }

    return writes;
}

void ConnTrafManager::finishFlowWrites(const QList<FlowWrite> &writes)
{
    for (const FlowWrite &write : writes) {
        write.flow->cleared = false;
        write.flow->edited = false;
        write.flow->connId = write.connId;
        write.flow->bytes = {};
    }

    removeClosedFlows();

    m_closedConns.clear();
}

void ConnTrafManager::limitClosedFlows()
{
    const auto closedCount = m_replacedFlows.size()
            + std::count_if(m_flows.cbegin(), m_flows.cend(),
                    [](const ConnTrafFlow &flow) { return flow.closed; });

    if (closedCount <= maxUnwrittenClosedFlows)
        return;

    qCWarning(LC) << "Closed connections are dropped:" << closedCount;

    removeClosedFlows();
}

void ConnTrafManager::removeClosedFlows()
{
    m_replacedFlows.clear();
    m_flows.removeIf([](const QHash<quint64, ConnTrafFlow>::iterator &it) { return it->closed; });
}

bool ConnTrafManager::doWriteFlows(QList<FlowWrite> &writes)
{
    if (!m_ids.setTrafHour(m_trafHour))
        return false;

    for (FlowWrite &write : writes) {
        if (!writeFlow(write))
            return false;
    }

    return writeClosedConns();
}

bool ConnTrafManager::writeFlow(FlowWrite &write)
{
    const ConnTrafFlow &flow = *write.flow;
    const LogEntryConn &conn = flow.conn;

    const qint64 appId = m_ids.appId(flow.path, ownConfAppId(conn));
    if (appId == ConnTrafIds::InvalidId)
        return false;

    const qint64 inheritAppId =
            flow.inheritPath.isEmpty() ? 0 : m_ids.appId(flow.inheritPath, conn.appId());
    if (inheritAppId == ConnTrafIds::InvalidId)
        return false;

    return writeConn(write, appId, inheritAppId) && writeHostTraf(flow, appId);
}

bool ConnTrafManager::writeConn(FlowWrite &write, qint64 appId, qint64 inheritAppId)
{
    const ConnTrafFlow &flow = *write.flow;

    const bool updated = write.connId != 0
            && doneVars(
                    ConnTrafSql::sqlUpdateConn, updateConnVars(flow, write.connId, inheritAppId));

    // The row may be deleted
    if (!updated && !insertConn(write, appId, inheritAppId))
        return false;

    if (!flow.closed) {
        return updated
                || doneVars(ConnTrafSql::sqlInsertConnFlow,
                        { write.connId, qint64(flow.conn.flowId()) });
    }

    // No row for a flow written on its closing only
    if (updated) {
        doneVars(ConnTrafSql::sqlDeleteConnFlow, { write.connId });
    }

    return true;
}

bool ConnTrafManager::insertConn(FlowWrite &write, qint64 appId, qint64 inheritAppId)
{
    if (!doneVars(ConnTrafSql::sqlInsertConn, insertConnVars(*write.flow, appId, inheritAppId)))
        return false;

    write.connId = sqliteDb()->lastInsertRowid();

    return true;
}

bool ConnTrafManager::writeHostTraf(const ConnTrafFlow &flow, qint64 appId)
{
    if (flow.bytes.isEmpty())
        return true;

    const LogEntryConn &conn = flow.conn;

    const qint64 hostId = m_ids.hostId(appId, hostName(conn));
    if (hostId == ConnTrafIds::InvalidId)
        return false;

    // The remote port of an inbound connection is random
    const quint16 hostPort = conn.inbound() ? conn.localPort() : conn.remotePort();

    // The other hosts are in one row
    const quint16 port = (hostId == ConnTrafIds::OtherHostId) ? 0 : hostPort;

    return doneVars(ConnTrafSql::sqlAddTrafHostHour,
            { m_trafHour, appId, hostId, port, conn.ipProto(), conn.inbound(), flow.bytes.inBytes,
                    flow.bytes.outBytes });
}

bool ConnTrafManager::writeClosedConns()
{
    for (auto it = m_closedConns.cbegin(); it != m_closedConns.cend(); ++it) {
        // The rows may be deleted
        doneVars(ConnTrafSql::sqlUpdateConnEnd, { it.key(), it.value() });
        doneVars(ConnTrafSql::sqlDeleteConnFlow, { it.key() });
    }

    // SQLite itself rolls the transaction back on some errors
    return !sqliteDb()->isAutoCommit();
}

bool ConnTrafManager::clearHistory()
{
    // No file till the history is enabled
    if (!FileUtil::fileExists(sqliteDb()->filePath()))
        return true;

    if (!beginClear() || !endClear(sqliteDb()->execute(ConnTrafSql::sqlDeleteAllHistory)))
        return false;

    for (OpenConn &openConn : m_openConns) {
        openConn.connId = 0;
    }

    for (ConnTrafFlow &flow : m_flows) {
        flow.clear();
    }

    return true;
}

bool ConnTrafManager::clearAppHistory(const QString &appPath)
{
    QList<quint64> flowIds;

    if (!beginClear() || !endClear(deleteAppRows(appPath, flowIds)))
        return false;

    // The deleted rows' ids are used anew
    for (const quint64 flowId : flowIds) {
        const auto openIt = m_openConns.find(flowId);
        if (openIt != m_openConns.end()) {
            openIt->connId = 0;
        }

        const auto it = m_flows.find(flowId);
        if (it != m_flows.end()) {
            it->clear();
        }
    }

    return true;
}

// Only the opened flows are left by the write, without unwritten traffic
bool ConnTrafManager::beginClear()
{
    return sqliteDb()->isOpened() && writeFlows(/*withYoung=*/true) && beginWriteTransaction();
}

bool ConnTrafManager::endClear(bool ok)
{
    endTransaction(ok);

    if (!ok)
        return false;

    m_ids.clear();

    sqliteDb()->vacuum(); // Vacuum outside of transaction

    emitHistoryChanged();

    return true;
}

bool ConnTrafManager::deleteAppRows(const QString &appPath, QList<quint64> &flowIds)
{
    const qint64 appId = DbQuery(sqliteDb())
                                 .sql(ConnTrafSql::sqlSelectAppId)
                                 .vars({ appPath })
                                 .execute()
                                 .toLongLong();
    if (appId == 0)
        return false;

    const bool ok = DbQuery(sqliteDb())
                            .sql(ConnTrafSql::sqlDeleteAppConnFlows)
                            .vars({ appId })
                            .walkRows([&](const SqliteStmt &stmt) {
                                flowIds.append(stmt.columnUInt64(0));
                                return true;
                            });
    if (!ok)
        return false;

    for (const char *sql : { ConnTrafSql::sqlDeleteAppConns, ConnTrafSql::sqlDeleteAppTraf }) {
        if (!DbQuery(sqliteDb()).sql(sql).vars({ appId }).executeOk())
            return false;
    }

    // The program stays, while it's of other programs' inherited connections
    return sqliteDb()->execute(ConnTrafSql::sqlDeleteUnusedApps)
            && sqliteDb()->execute(ConnTrafSql::sqlDeleteUnusedHosts);
}

void ConnTrafManager::deleteOldRows()
{
    const qint32 trafHour = DateUtil::getUnixHour(DateUtil::getUnixTime());
    if (m_deletedHour == trafHour || !beginWriteTransaction())
        return;

    bool deleted = deleteOldConns(trafHour) || deleteExcessConns();
    deleted |= deleteOldTraf(trafHour);

    if (!commitTransaction())
        return;

    // The rest is deleted by the next flushes
    if (deleted) {
        emitHistoryChanged();
    } else {
        m_deletedHour = trafHour;
    }
}

bool ConnTrafManager::deleteOldConns(qint32 trafHour)
{
    const int keepDays = Fort::ini().histConnKeepDays();
    if (keepDays < 0)
        return false;

    const qint64 oldTime = DateUtil::toUnixTime(trafHour - 24 * keepDays);

    return doneVars(ConnTrafSql::sqlDeleteOldConns, { oldTime, maxDeleteConns });
}

bool ConnTrafManager::deleteExcessConns()
{
    const int keepCount = Fort::ini().histConnKeepCount();
    if (keepCount <= 0)
        return false;

    return doneVars(ConnTrafSql::sqlDeleteExcessConns, { keepCount, maxDeleteConns });
}

bool ConnTrafManager::deleteOldTraf(qint32 trafHour)
{
    const int keepDays = Fort::ini().histTrafKeepDays();
    if (keepDays < 0)
        return false;

    const qint32 oldHour = trafHour - 24 * keepDays;

    if (doneVars(ConnTrafSql::sqlDeleteOldTrafHostHour, { oldHour, maxDeleteHours }))
        return true;

    // Not used by the kept hours
    const bool hostsDeleted = doneVars(ConnTrafSql::sqlDeleteOldHosts, { oldHour });
    const bool appsDeleted = doneVars(ConnTrafSql::sqlDeleteOldApps, { oldHour });

    return hostsDeleted || appsDeleted;
}

bool ConnTrafManager::doneVars(const char *sql, const QVariantList &vars)
{
    SqliteStmt *stmt = sqliteDb()->stmt(sql);

    return stmt->bindVars(vars) && sqliteDb()->done(stmt);
}
