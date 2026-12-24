#ifndef CONNTRAFSQL_H
#define CONNTRAFSQL_H

class ConnTrafSql
{
public:
    static const char *const sqlSelectAppId;
    static const char *const sqlUpsertApp;
    static const char *const sqlUpsertHost;
    static const char *const sqlSelectHourHosts;

    static const char *const sqlInsertConn;
    static const char *const sqlUpdateConn;
    static const char *const sqlUpdateConnEnd;

    static const char *const sqlInsertConnFlow;
    static const char *const sqlSelectConnFlows;
    static const char *const sqlDeleteConnFlow;
    static const char *const sqlDeleteOldConnFlows;
    static const char *const sqlDeleteAllConnFlows;

    static const char *const sqlAddTrafHostHour;

    static const char *const sqlDeleteOldConns;
    static const char *const sqlDeleteExcessConns;
    static const char *const sqlDeleteOldTrafHostHour;
    static const char *const sqlDeleteOldHosts;
    static const char *const sqlDeleteOldApps;

    static const char *const sqlDeleteAllHistory;

    static const char *const sqlDeleteAppConnFlows;
    static const char *const sqlDeleteAppConns;
    static const char *const sqlDeleteAppTraf;
    static const char *const sqlDeleteUnusedApps;
    static const char *const sqlDeleteUnusedHosts;
};

#endif // CONNTRAFSQL_H
