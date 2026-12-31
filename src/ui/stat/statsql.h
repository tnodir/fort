#ifndef STATSQL_H
#define STATSQL_H

class StatSql
{
public:
    static const char *const sqlSelectAppId;
    static const char *const sqlSelectStatAppIds;
    static const char *const sqlInsertAppId;
    static const char *const sqlUpdateConfAppId;
    static const char *const sqlDeleteAppId;

    static const char *const sqlAddTrafAppHour;
    static const char *const sqlAddTrafAppDay;
    static const char *const sqlAddTrafAppMonth;
    static const char *const sqlAddTrafAppTotal;

    static const char *const sqlAddTrafHour;
    static const char *const sqlAddTrafDay;
    static const char *const sqlAddTrafMonth;

    static const char *const sqlSelectMinTrafAppHour;
    static const char *const sqlSelectMinTrafAppDay;
    static const char *const sqlSelectMinTrafAppMonth;
    static const char *const sqlSelectMinTrafAppTotal;

    static const char *const sqlSelectMinTrafHour;
    static const char *const sqlSelectMinTrafDay;
    static const char *const sqlSelectMinTrafMonth;
    static const char *const sqlSelectMinTrafTotal;

    static const char *const sqlSelectTrafAppHour;
    static const char *const sqlSelectTrafAppDay;
    static const char *const sqlSelectTrafAppMonth;
    static const char *const sqlSelectTrafAppTotal;

    static const char *const sqlSelectTrafHour;
    static const char *const sqlSelectTrafDay;
    static const char *const sqlSelectTrafMonth;
    static const char *const sqlSelectTrafTotal;

    static const char *const sqlSelectTrafAppHourRange;
    static const char *const sqlSelectTrafAppDayRange;
    static const char *const sqlSelectTrafAppMonthRange;

    static const char *const sqlSelectTrafHourRange;
    static const char *const sqlSelectTrafDayRange;
    static const char *const sqlSelectTrafMonthRange;

    static const char *const sqlDeleteTrafAppHour;
    static const char *const sqlDeleteTrafAppDay;
    static const char *const sqlDeleteTrafAppMonth;

    static const char *const sqlDeleteTrafHour;
    static const char *const sqlDeleteTrafDay;
    static const char *const sqlDeleteTrafMonth;

    static const char *const sqlDeleteAppTrafHour;
    static const char *const sqlDeleteAppTrafDay;
    static const char *const sqlDeleteAppTrafMonth;
    static const char *const sqlDeleteAppTrafTotal;

    static const char *const sqlResetAppTrafTotals;
    static const char *const sqlDeleteAllTraffic;

    static const char *const sqlInsertConn;
    static const char *const sqlInsertPendingConn;
    static const char *const sqlSelectConnFlow;
    static const char *const sqlDeleteConnById;
    static const char *const sqlDeleteFlowConns;
    static const char *const sqlDeleteTimedOutConns;
    static const char *const sqlSelectPendingConnApps;
    static const char *const sqlSelectAppPendingConns;
    static const char *const sqlSelectAppPendingConnsCount;
    static const char *const sqlSelectProcPendingConnIds;
    static const char *const sqlSelectPendingConnIds;

    static const char *const sqlSelectMinMaxConnId;
    static const char *const sqlSelectMaxConnId;
    static const char *const sqlDeleteAppConns;
    static const char *const sqlSelectConnIdsAfter;

    static const char *const sqlUpdateConnId;

    static const char *const sqlUpdateConnHost;
    static const char *const sqlSelectConnHosts;

    static const char *const sqlDeleteConn;
    static const char *const sqlDeleteConnApps;

    static const char *const sqlDeleteAllConn;
    static const char *const sqlDeleteAllApps;
};

#endif // STATSQL_H
