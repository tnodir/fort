#include "conntrafsql.h"

const char *const ConnTrafSql::sqlSelectAppId = "SELECT app_id FROM app WHERE path = ?1;";

// The program's id is of its last own connection: an inherited one has none
const char *const ConnTrafSql::sqlUpsertApp =
        "INSERT INTO app(conf_app_id, path, traf_time) VALUES(?1, ?2, ?3)"
        "  ON CONFLICT(path) DO UPDATE SET conf_app_id = IFNULL(?1, conf_app_id),"
        "    traf_time = MAX(traf_time, ?3)"
        "  RETURNING app_id;";

const char *const ConnTrafSql::sqlUpsertHost =
        "INSERT INTO host(name, traf_time) VALUES(?1, ?2)"
        "  ON CONFLICT(name) DO UPDATE SET traf_time = MAX(traf_time, ?2)"
        "  RETURNING host_id;";

const char *const ConnTrafSql::sqlSelectHourHosts =
        "SELECT DISTINCT t.app_id, t.host_id, h.name FROM traffic_host_hour t"
        "  JOIN host h ON h.host_id = t.host_id"
        "  WHERE t.traf_time = ?1;";

const char *const ConnTrafSql::sqlInsertConn =
        "INSERT INTO conn(app_id, conn_time, process_id, reason, terminated, inherited, injected,"
        "    proxy_relay, proxy_id, inherit_app_id, inbound, local_net, ip_proto, local_port,"
        "    remote_port, local_ip, remote_ip, local_ip6, remote_ip6, remote_host, country,"
        "    zone_id, rule_id, end_time, in_bytes, out_bytes)"
        "  VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16, ?17,"
        "    ?18, ?19, ?20, ?21, ?22, ?23, ?24, ?25, ?26);";

const char *const ConnTrafSql::sqlUpdateConn =
        "UPDATE conn SET reason = ?2, terminated = ?3, inherited = ?4, inherit_app_id = ?5,"
        "    remote_host = IFNULL(?6, remote_host), zone_id = ?7, rule_id = ?8, end_time = ?9,"
        "    in_bytes = in_bytes + ?10, out_bytes = out_bytes + ?11"
        "  WHERE conn_id = ?1;";

const char *const ConnTrafSql::sqlUpdateConnEnd =
        "UPDATE conn SET end_time = MAX(end_time, ?2) WHERE conn_id = ?1;";

const char *const ConnTrafSql::sqlInsertConnFlow =
        "INSERT OR REPLACE INTO conn_flow(conn_id, flow_id) VALUES(?1, ?2);";

const char *const ConnTrafSql::sqlSelectConnFlows =
        "SELECT t.flow_id, t.conn_id, c.conn_time, c.process_id, c.ip_proto, c.local_port,"
        "    c.remote_port, c.local_ip, c.remote_ip, c.local_ip6, c.remote_ip6"
        "  FROM conn_flow t"
        "  JOIN conn c ON c.conn_id = t.conn_id;";

const char *const ConnTrafSql::sqlDeleteConnFlow = "DELETE FROM conn_flow WHERE conn_id = ?1;";

const char *const ConnTrafSql::sqlDeleteOldConnFlows =
        "DELETE FROM conn_flow AS t"
        "  WHERE NOT EXISTS ("
        "    SELECT 1 FROM conn c WHERE c.conn_id = t.conn_id AND c.conn_time >= ?1"
        "  );";

const char *const ConnTrafSql::sqlDeleteAllConnFlows = "DELETE FROM conn_flow;";

const char *const ConnTrafSql::sqlAddTrafHostHour =
        "INSERT INTO traffic_host_hour(traf_time, app_id, host_id, port, ip_proto, inbound,"
        "    in_bytes, out_bytes)"
        "  VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8)"
        "  ON CONFLICT(traf_time, app_id, host_id, port, ip_proto, inbound) DO UPDATE"
        "  SET in_bytes = in_bytes + ?7, out_bytes = out_bytes + ?8;";

/* The opened connections are kept */
#define SQL_DELETE_CLOSED_CONNS(where)                                                             \
    "DELETE FROM conn WHERE conn_id IN ("                                                          \
    "  SELECT conn_id FROM conn"                                                                   \
    "    WHERE " where " AND conn_id NOT IN (SELECT conn_id FROM conn_flow)"                       \
    "    LIMIT ?2);"

const char *const ConnTrafSql::sqlDeleteOldConns =
        SQL_DELETE_CLOSED_CONNS("conn_time < ?1 AND end_time < ?1");

/* The ids have gaps after a program's clearing */
const char *const ConnTrafSql::sqlDeleteExcessConns = SQL_DELETE_CLOSED_CONNS(
        "conn_id <= (SELECT conn_id FROM conn ORDER BY conn_id DESC LIMIT 1 OFFSET ?1)");

/* The oldest hours, a limited count of them */
const char *const ConnTrafSql::sqlDeleteOldTrafHostHour =
        "DELETE FROM traffic_host_hour"
        "  WHERE traf_time < MIN(?1, (SELECT MIN(traf_time) FROM traffic_host_hour) + ?2);";

const char *const ConnTrafSql::sqlDeleteOldHosts = "DELETE FROM host WHERE traf_time < ?1;";

#define SQL_DELETE_APPS_WITHOUT_CONNS(where)                                                       \
    "DELETE FROM app AS t"                                                                         \
    "  WHERE " where "    AND NOT EXISTS (SELECT 1 FROM conn c WHERE c.app_id = t.app_id)"         \
    "    AND NOT EXISTS (SELECT 1 FROM conn c WHERE c.inherit_app_id = t.app_id);"

const char *const ConnTrafSql::sqlDeleteOldApps = SQL_DELETE_APPS_WITHOUT_CONNS("traf_time < ?1");

const char *const ConnTrafSql::sqlDeleteAllHistory = "DELETE FROM conn;"
                                                     "DELETE FROM conn_flow;"
                                                     "DELETE FROM traffic_host_hour;"
                                                     "DELETE FROM host;"
                                                     "DELETE FROM app;";

const char *const ConnTrafSql::sqlDeleteAppConnFlows =
        "DELETE FROM conn_flow"
        "  WHERE conn_id IN (SELECT conn_id FROM conn WHERE app_id = ?1)"
        "  RETURNING flow_id;";

const char *const ConnTrafSql::sqlDeleteAppConns = "DELETE FROM conn WHERE app_id = ?1;";

const char *const ConnTrafSql::sqlDeleteAppTraf =
        "DELETE FROM traffic_host_hour WHERE app_id = ?1;";

const char *const ConnTrafSql::sqlDeleteUnusedApps =
        SQL_DELETE_APPS_WITHOUT_CONNS("app_id NOT IN (SELECT app_id FROM traffic_host_hour)");

const char *const ConnTrafSql::sqlDeleteUnusedHosts =
        "DELETE FROM host WHERE host_id NOT IN (SELECT host_id FROM traffic_host_hour);";
