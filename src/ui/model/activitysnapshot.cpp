#include "activitysnapshot.h"

#include <QSet>

#include <sqlite/dbquery.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <activity/activitymanager.h>
#include <fortglobal.h>
#include <model/conntextmatcher.h>
#include <util/net/netdbutil.h>
#include <util/net/netutil.h>

using namespace Fort;

namespace {

// All the processes or only the ones with flows or listening sockets
inline constexpr const char *sqlSelectProcs =
        "SELECT pid, app_id, parent_pid, path, parent_path FROM proc"
        "  WHERE ?1"
        "    OR EXISTS (SELECT 1 FROM flow WHERE flow.pid = proc.pid)"
        "    OR EXISTS (SELECT 1 FROM listen WHERE listen.pid = proc.pid);";

inline constexpr const char *sqlSelectFlows =
        "SELECT flow_id, pid, terminated, inherited, injected, proxied, proxy_relay, proxy_id,"
        "    inbound, loopback, local_net, reason, ip_proto, zone_id, rule_id, local_port,"
        "    remote_port, local_ip, remote_ip, local_ip6, remote_ip6, remote_host, country,"
        "    inherit_path, conn_time, in_bytes, out_bytes, in_speed, out_speed"
        "  FROM flow;";

inline constexpr const char *sqlSelectListens =
        "SELECT listen_id, pid, local_port, local_ip, local_ip6, listen_time FROM listen;";

ActivityProcRow readProcRow(const SqliteStmt &stmt)
{
    ActivityProcRow row;
    row.pid = stmt.columnUInt(0);
    row.appId = stmt.columnInt64(1);
    row.parentPid = stmt.columnUInt(2);
    row.path = stmt.columnText(3);
    row.parentPath = stmt.columnText(4);
    return row;
}

ActivityFlowRow readFlowRow(const SqliteStmt &stmt)
{
    ActivityFlowRow row;
    row.id = stmt.columnUInt64(0);
    row.pid = stmt.columnUInt(1);
    row.terminated = stmt.columnBool(2);
    row.inherited = stmt.columnBool(3);
    row.injected = stmt.columnBool(4);
    row.proxied = stmt.columnBool(5);
    row.proxyRelay = stmt.columnBool(6);
    row.proxyId = quint8(stmt.columnInt(7));
    row.inbound = stmt.columnBool(8);
    row.loopback = stmt.columnBool(9);
    row.localNet = stmt.columnBool(10);
    row.reason = quint8(stmt.columnInt(11));
    row.ipProto = quint8(stmt.columnInt(12));
    row.zoneId = quint8(stmt.columnInt(13));
    row.ruleId = quint16(stmt.columnInt(14));
    row.localPort = quint16(stmt.columnInt(15));
    row.remotePort = quint16(stmt.columnInt(16));

    const bool isIPv6 = NetDbUtil::columnIsIPv6(stmt, 17);

    row.isIPv6 = isIPv6;
    row.localIp = NetDbUtil::columnIp(stmt, 17, 19, isIPv6);
    row.remoteIp = NetDbUtil::columnIp(stmt, 18, 20, isIPv6);

    row.remoteHost = stmt.columnText(21);
    row.country = quint16(stmt.columnInt(22));
    row.inheritAppPath = stmt.columnText(23);
    row.connTime = stmt.columnUnixTime(24);
    row.traf.inBytes = stmt.columnInt64(25);
    row.traf.outBytes = stmt.columnInt64(26);
    row.traf.inSpeed = stmt.columnInt64(27);
    row.traf.outSpeed = stmt.columnInt64(28);
    return row;
}

// Its connections are inbound
ActivityFlowRow readListenRow(const SqliteStmt &stmt)
{
    ActivityFlowRow row;
    row.listen = true;
    row.inbound = true;
    row.id = stmt.columnUInt64(0);
    row.pid = stmt.columnUInt(1);
    row.ipProto = NetUtil::ProtoTcp;
    row.localPort = quint16(stmt.columnInt(2));

    const bool isIPv6 = NetDbUtil::columnIsIPv6(stmt, 3);

    row.isIPv6 = isIPv6;
    row.localIp = NetDbUtil::columnIp(stmt, 3, 4, isIPv6);

    row.connTime = stmt.columnUnixTime(5);
    return row;
}

template<class Fill>
bool readRows(SqliteDb *db, const char *sql, const QVariantList &vars, Fill fill)
{
    SqliteStmt stmt;
    if (!DbQuery(db).sql(sql).vars(vars).prepare(stmt))
        return false;

    SqliteStmt::StepResult res;
    while ((res = stmt.step()) == SqliteStmt::StepRow) {
        fill(stmt);
    }

    return res == SqliteStmt::StepDone;
}

ActivityAppKey appKeyOf(const ActivityProcRow &row)
{
    if (row.appId != 0) {
        return { .appId = row.appId };
    }

    return { .path = row.path };
}

ActivityShownProc &shownProcOf(ActivityShown &shown, const ActivitySnapshot &snapshot, quint32 pid)
{
    auto it = shown.procs.find(pid);
    if (it != shown.procs.end()) {
        return *it;
    }

    ActivityShownProc proc;
    proc.row = snapshot.procs.value(pid);
    proc.row.pid = pid;
    proc.appKey = appKeyOf(proc.row);

    return *shown.procs.insert(pid, proc);
}

}

bool ActivitySnapshot::read(bool allProcs)
{
    SqliteDb *db = activityManager()->sqliteDb();

    // The tables of one commit: a client reads while the master writes
    const bool inTransaction = db->beginTransaction();

    bool ok = readRows(db, sqlSelectProcs, { allProcs }, [&](const SqliteStmt &stmt) {
        const auto row = readProcRow(stmt);
        procs.insert(row.pid, row);
    });

    ok = ok && readRows(db, sqlSelectFlows, {}, [&](const SqliteStmt &stmt) {
        const auto row = readFlowRow(stmt);
        flows.insert(row.key(), row);
    });

    ok = ok && readRows(db, sqlSelectListens, {}, [&](const SqliteStmt &stmt) {
        const auto row = readListenRow(stmt);
        flows.insert(row.key(), row);
    });

    if (inTransaction) {
        db->endTransaction(/*ok=*/false);
    }

    return ok;
}

void ActivitySnapshot::removeUnmatchedFlows(const TextMatcher &textMatcher)
{
    ConnTextMatcher connMatcher(textMatcher);

    flows.removeIf([&](const auto &it) {
        const ActivityProcRow proc = procs.value(it->pid);

        Conn conn = it.value();
        conn.appPath = proc.path;

        return !connMatcher.isConnMatched(conn, proc.serviceNames);
    });
}

ActivityShown ActivityShown::build(const ActivitySnapshot &snapshot, bool groupByApps)
{
    ActivityShown shown;

    // The processes without flows too, if read
    for (const auto &proc : snapshot.procs) {
        shownProcOf(shown, snapshot, proc.pid);
    }

    for (const auto &flow : snapshot.flows) {
        auto &totals = shownProcOf(shown, snapshot, flow.pid).totals;

        ++totals.flowCount;
        totals.traf += flow.traf;
    }

    if (!groupByApps)
        return shown;

    for (const auto &proc : std::as_const(shown.procs)) {
        shown.apps[proc.appKey] += proc.totals;
    }

    return shown;
}

void ActivityShown::removeUnmatchedProcs(
        const ActivitySnapshot &snapshot, const TextMatcher &textMatcher)
{
    QSet<quint32> pids;
    for (const auto &flow : snapshot.flows) {
        pids.insert(flow.pid);
    }

    ConnTextMatcher connMatcher(textMatcher);

    procs.removeIf([&](const auto &it) {
        if (pids.contains(it.key()))
            return false;

        // A process with unmatched flows isn't matched by its path and PID alone
        return it->totals.flowCount != 0
                || !connMatcher.isProcMatched(it->row.path, it.key(), it->row.serviceNames);
    });

    QSet<ActivityAppKey> appKeys;
    for (const auto &proc : std::as_const(procs)) {
        appKeys.insert(proc.appKey);
    }

    apps.removeIf([&](const auto &it) { return !appKeys.contains(it.key()); });
}
