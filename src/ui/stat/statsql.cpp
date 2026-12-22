#include "statsql.h"

const char *const StatSql::sqlSelectAppId = "SELECT app_id FROM app WHERE path = ?1;";

const char *const StatSql::sqlInsertAppId = "INSERT INTO app(conf_app_id, path, name, creat_time)"
                                            "  VALUES(?1, ?2, ?3, ?4);";

const char *const StatSql::sqlDeleteAppId = "DELETE FROM app WHERE app_id = ?1 RETURNING path;";

const char *const StatSql::sqlInsertTrafAppHour =
        "INSERT INTO traffic_app_hour(app_id, traf_time, in_bytes, out_bytes)"
        "  VALUES(?4, ?1, ?2, ?3);";

const char *const StatSql::sqlInsertTrafAppDay =
        "INSERT INTO traffic_app_day(app_id, traf_time, in_bytes, out_bytes)"
        "  VALUES(?4, ?1, ?2, ?3);";

const char *const StatSql::sqlInsertTrafAppMonth =
        "INSERT INTO traffic_app_month(app_id, traf_time, in_bytes, out_bytes)"
        "  VALUES(?4, ?1, ?2, ?3);";

const char *const StatSql::sqlInsertTrafAppTotal =
        "INSERT INTO traffic_app(app_id, traf_time, in_bytes, out_bytes)"
        "  VALUES(?4, ?1, ?2, ?3);";

const char *const StatSql::sqlInsertTrafHour =
        "INSERT INTO traffic_hour(traf_time, in_bytes, out_bytes)"
        "  VALUES(?1, ?2, ?3);";

const char *const StatSql::sqlInsertTrafDay =
        "INSERT INTO traffic_day(traf_time, in_bytes, out_bytes)"
        "  VALUES(?1, ?2, ?3);";

const char *const StatSql::sqlInsertTrafMonth =
        "INSERT INTO traffic_month(traf_time, in_bytes, out_bytes)"
        "  VALUES(?1, ?2, ?3);";

const char *const StatSql::sqlUpdateTrafAppHour = "UPDATE traffic_app_hour"
                                                  "  SET in_bytes = in_bytes + ?2,"
                                                  "    out_bytes = out_bytes + ?3"
                                                  "  WHERE app_id = ?4 AND traf_time = ?1;";

const char *const StatSql::sqlUpdateTrafAppDay = "UPDATE traffic_app_day"
                                                 "  SET in_bytes = in_bytes + ?2,"
                                                 "    out_bytes = out_bytes + ?3"
                                                 "  WHERE app_id = ?4 AND traf_time = ?1;";

const char *const StatSql::sqlUpdateTrafAppMonth = "UPDATE traffic_app_month"
                                                   "  SET in_bytes = in_bytes + ?2,"
                                                   "    out_bytes = out_bytes + ?3"
                                                   "  WHERE app_id = ?4 AND traf_time = ?1;";

const char *const StatSql::sqlUpdateTrafAppTotal = "UPDATE traffic_app"
                                                   "  SET in_bytes = in_bytes + ?2,"
                                                   "    out_bytes = out_bytes + ?3"
                                                   "  WHERE app_id = ?4 AND 0 != ?1;";

const char *const StatSql::sqlUpdateTrafHour = "UPDATE traffic_hour"
                                               "  SET in_bytes = in_bytes + ?2,"
                                               "    out_bytes = out_bytes + ?3"
                                               "  WHERE traf_time = ?1;";

const char *const StatSql::sqlUpdateTrafDay = "UPDATE traffic_day"
                                              "  SET in_bytes = in_bytes + ?2,"
                                              "    out_bytes = out_bytes + ?3"
                                              "  WHERE traf_time = ?1;";

const char *const StatSql::sqlUpdateTrafMonth = "UPDATE traffic_month"
                                                "  SET in_bytes = in_bytes + ?2,"
                                                "    out_bytes = out_bytes + ?3"
                                                "  WHERE traf_time = ?1;";

const char *const StatSql::sqlSelectMinTrafAppHour = "SELECT min(traf_time) FROM traffic_app_hour"
                                                     "  WHERE app_id = ?1;";

const char *const StatSql::sqlSelectMinTrafAppDay = "SELECT min(traf_time) FROM traffic_app_day"
                                                    "  WHERE app_id = ?1;";

const char *const StatSql::sqlSelectMinTrafAppMonth = "SELECT min(traf_time) FROM traffic_app_month"
                                                      "  WHERE app_id = ?1;";

const char *const StatSql::sqlSelectMinTrafAppTotal =
        "SELECT traf_time FROM traffic_app WHERE app_id = ?1;";

const char *const StatSql::sqlSelectMinTrafHour = "SELECT min(traf_time) FROM traffic_hour;";

const char *const StatSql::sqlSelectMinTrafDay = "SELECT min(traf_time) FROM traffic_app_day;";

const char *const StatSql::sqlSelectMinTrafMonth = "SELECT min(traf_time) FROM traffic_app_month;";

const char *const StatSql::sqlSelectMinTrafTotal = "SELECT min(traf_time) FROM traffic_app;";

const char *const StatSql::sqlSelectTrafAppHour = "SELECT in_bytes, out_bytes"
                                                  "  FROM traffic_app_hour"
                                                  "  WHERE app_id = ?2 AND traf_time = ?1;";

const char *const StatSql::sqlSelectTrafAppDay = "SELECT in_bytes, out_bytes"
                                                 "  FROM traffic_app_day"
                                                 "  WHERE app_id = ?2 AND traf_time = ?1;";

const char *const StatSql::sqlSelectTrafAppMonth = "SELECT in_bytes, out_bytes"
                                                   "  FROM traffic_app_month"
                                                   "  WHERE app_id = ?2 AND traf_time = ?1;";

const char *const StatSql::sqlSelectTrafAppTotal = "SELECT in_bytes, out_bytes"
                                                   "  FROM traffic_app"
                                                   "  WHERE app_id = ?2 AND 0 != ?1;";

const char *const StatSql::sqlSelectTrafHour = "SELECT in_bytes, out_bytes"
                                               "  FROM traffic_hour WHERE traf_time = ?1;";

const char *const StatSql::sqlSelectTrafDay = "SELECT in_bytes, out_bytes"
                                              "  FROM traffic_day WHERE traf_time = ?1;";

const char *const StatSql::sqlSelectTrafMonth = "SELECT in_bytes, out_bytes"
                                                "  FROM traffic_month WHERE traf_time = ?1;";

const char *const StatSql::sqlSelectTrafTotal = "SELECT sum(in_bytes), sum(out_bytes)"
                                                "  FROM traffic_app WHERE 0 != ?1;";

const char *const StatSql::sqlSelectTrafAppHourRange =
        "SELECT traf_time, in_bytes, out_bytes FROM traffic_app_hour"
        "  WHERE app_id = ?3 AND traf_time BETWEEN ?1 AND ?2"
        "  ORDER BY traf_time DESC;";

const char *const StatSql::sqlSelectTrafAppDayRange =
        "SELECT traf_time, in_bytes, out_bytes FROM traffic_app_day"
        "  WHERE app_id = ?3 AND traf_time BETWEEN ?1 AND ?2"
        "  ORDER BY traf_time DESC;";

const char *const StatSql::sqlSelectTrafAppMonthRange =
        "SELECT traf_time, in_bytes, out_bytes FROM traffic_app_month"
        "  WHERE app_id = ?3 AND traf_time BETWEEN ?1 AND ?2"
        "  ORDER BY traf_time DESC;";

const char *const StatSql::sqlSelectTrafHourRange =
        "SELECT traf_time, in_bytes, out_bytes FROM traffic_hour"
        "  WHERE traf_time BETWEEN ?1 AND ?2 ORDER BY traf_time DESC;";

const char *const StatSql::sqlSelectTrafDayRange =
        "SELECT traf_time, in_bytes, out_bytes FROM traffic_day"
        "  WHERE traf_time BETWEEN ?1 AND ?2 ORDER BY traf_time DESC;";

const char *const StatSql::sqlSelectTrafMonthRange =
        "SELECT traf_time, in_bytes, out_bytes FROM traffic_month"
        "  WHERE traf_time BETWEEN ?1 AND ?2 ORDER BY traf_time DESC;";

const char *const StatSql::sqlDeleteTrafAppHour = "DELETE FROM traffic_app_hour"
                                                  "  WHERE traf_time < ?1 AND app_id > 0;";

const char *const StatSql::sqlDeleteTrafAppDay = "DELETE FROM traffic_app_day"
                                                 "  WHERE traf_time < ?1 AND app_id > 0;";

const char *const StatSql::sqlDeleteTrafAppMonth = "DELETE FROM traffic_app_month"
                                                   "  WHERE traf_time < ?1 AND app_id > 0;";

const char *const StatSql::sqlDeleteTrafHour = "DELETE FROM traffic_hour WHERE traf_time < ?1;";

const char *const StatSql::sqlDeleteTrafDay = "DELETE FROM traffic_day WHERE traf_time < ?1;";

const char *const StatSql::sqlDeleteTrafMonth = "DELETE FROM traffic_month WHERE traf_time < ?1;";

const char *const StatSql::sqlDeleteAppTrafHour = "DELETE FROM traffic_app_hour"
                                                  "  WHERE app_id = ?1;";

const char *const StatSql::sqlDeleteAppTrafDay = "DELETE FROM traffic_app_day"
                                                 "  WHERE app_id = ?1;";

const char *const StatSql::sqlDeleteAppTrafMonth = "DELETE FROM traffic_app_month"
                                                   "  WHERE app_id = ?1;";

const char *const StatSql::sqlDeleteAppTrafTotal = "DELETE FROM traffic_app"
                                                   "  WHERE app_id = ?1;";

const char *const StatSql::sqlResetAppTrafTotals =
        "UPDATE traffic_app"
        "  SET traf_time = ?1, in_bytes = 0, out_bytes = 0;";

const char *const StatSql::sqlDeleteAllTraffic = "DELETE FROM traffic_app;"
                                                 "DELETE FROM traffic_app_hour;"
                                                 "DELETE FROM traffic_app_day;"
                                                 "DELETE FROM traffic_app_month;"
                                                 "DELETE FROM traffic_hour;"
                                                 "DELETE FROM traffic_day;"
                                                 "DELETE FROM traffic_month;"
                                                 "DELETE FROM app;";

/* A variant appends its columns and values */
#define INSERT_CONN_COLUMNS                                                                        \
    "INSERT INTO conn(app_id, conn_time, process_id, reason, blocked, dropped, alerted,"           \
    "    terminated, inherited, injected, proxied, proxy_relay, proxy_id, inbound, ip_proto,"      \
    "    local_port, remote_port, local_ip, remote_ip, local_ip6, remote_ip6, remote_host,"        \
    "    country, zone_id, rule_id, loopback, local_net, inherit_app_id"

#define INSERT_CONN_VALUES                                                                         \
    "  VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16, ?17,"         \
    "    ?18, ?19, ?20, ?21, ?22, ?23, ?24, ?25, ?26, ?27, ?28"

const char *const StatSql::sqlInsertConn = INSERT_CONN_COLUMNS ")" INSERT_CONN_VALUES ");";

const char *const StatSql::sqlInsertPendingConn =
        INSERT_CONN_COLUMNS ", flow_id, app_asked)" INSERT_CONN_VALUES ", ?29, ?30);";

const char *const StatSql::sqlSelectConnFlow =
        "SELECT flow_id, inbound FROM conn WHERE conn_id = ?1 AND conn_time > ?2;";

const char *const StatSql::sqlDeleteConnById = "DELETE FROM conn WHERE conn_id = ?1;";

const char *const StatSql::sqlDeleteTimedOutConns =
        "DELETE FROM conn WHERE conn_time <= ?1 RETURNING flow_id;";

const char *const StatSql::sqlSelectOldestConnApp =
        "SELECT a.conf_app_id, a.path FROM conn t"
        "  JOIN app a ON a.app_id = t.app_id"
        "    AND IFNULL(a.conf_app_id, -1) <> ?2 AND a.path <> ?3"
        "  WHERE t.conn_time > ?1"
        "  ORDER BY t.conn_id LIMIT 1;";

/* By the app deciding the connection: the inherited one, if any */
const char *const StatSql::sqlSelectAppPendingConns =
        "SELECT t.conn_id, t.flow_id FROM conn t"
        "  JOIN app a ON a.app_id = IFNULL(t.inherit_app_id, t.app_id)"
        "  WHERE (a.conf_app_id = ?1 OR a.path = ?2)"
        "    AND t.conn_time > ?3 AND t.app_asked;";

const char *const StatSql::sqlSelectAppPendingConnsCount =
        "SELECT COUNT(*) FROM conn t"
        "  JOIN app a ON a.app_id = t.app_id"
        "  LEFT JOIN app ia ON ia.app_id = t.inherit_app_id"
        "  WHERE (a.conf_app_id = ?1 OR a.path = ?2 OR ia.conf_app_id = ?1 OR ia.path = ?2)"
        "    AND t.conn_time > ?3;";

const char *const StatSql::sqlSelectProcPendingConnIds =
        "SELECT conn_id FROM conn WHERE process_id = ?1;";

const char *const StatSql::sqlSelectPendingConnIds =
        "SELECT conn_id FROM conn WHERE conn_id >= ?1 AND conn_time > ?2;";

const char *const StatSql::sqlSelectMinMaxConnId = "SELECT MIN(conn_id), MAX(conn_id) FROM conn;";

const char *const StatSql::sqlSelectMaxConnId = "SELECT MAX(conn_id) FROM conn;";

/* The program's connections, including the inherited ones: the Program Connections' list */
#define SQL_WITH_APP_IDS                                                                           \
    "WITH a AS ("                                                                                  \
    "  SELECT app_id FROM app"                                                                     \
    "    WHERE conf_app_id = ?1 OR path = ?2"                                                      \
    ")"

#define SQL_WHERE_APP_CONNS                                                                        \
    "  WHERE app_id IN (SELECT app_id FROM a)"                                                     \
    "    OR inherit_app_id IN (SELECT app_id FROM a)"

const char *const StatSql::sqlDeleteAppConns =
        SQL_WITH_APP_IDS "DELETE FROM conn" SQL_WHERE_APP_CONNS "  RETURNING conn_id;";

const char *const StatSql::sqlSelectConnIdsAfter =
        "SELECT conn_id FROM conn WHERE conn_id > ?1 ORDER BY conn_id;";

const char *const StatSql::sqlUpdateConnId = "UPDATE conn SET conn_id = ?1 WHERE conn_id = ?2;";

const char *const StatSql::sqlUpdateConnHost = "UPDATE conn SET remote_host = ?1"
                                               "  WHERE conn_id > ?2 AND process_id = ?3"
                                               "    AND remote_ip IS ?4 AND remote_ip6 IS ?5"
                                               "    AND remote_host IS NOT ?1;";

const char *const StatSql::sqlSelectConnHosts = "SELECT conn_id, remote_host FROM conn"
                                                "  WHERE conn_id >= ?1 AND remote_host IS NOT NULL"
                                                "  ORDER BY conn_id;";

const char *const StatSql::sqlDeleteConn = "DELETE FROM conn WHERE conn_id <= ?1;";

const char *const StatSql::sqlDeleteConnApps =
        "DELETE FROM app as t"
        "  WHERE NOT EXISTS ("
        "    SELECT 1 FROM conn c WHERE c.app_id = t.app_id LIMIT 1"
        "  ) AND NOT EXISTS ("
        "    SELECT 1 FROM conn c WHERE c.inherit_app_id = t.app_id LIMIT 1"
        "  );";

const char *const StatSql::sqlDeleteAllConn = "DELETE FROM conn;";

const char *const StatSql::sqlDeleteAllApps = "DELETE FROM app;";
