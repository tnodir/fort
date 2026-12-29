#ifndef CONFAPPSQL_H
#define CONFAPPSQL_H

class ConfAppSql
{
public:
    static const char *const sqlSelectApp; // without a WHERE
    static const char *const sqlSelectAppById;
    static const char *const sqlSelectApps;
    static const char *const sqlSelectAppsToPurge;
    static const char *const sqlSelectAppsWithParked;
    static const char *const sqlSelectMinEndApp;
    static const char *const sqlSelectMaxAlertAppId;
    static const char *const sqlSelectEndedApps;
    static const char *const sqlSelectAppIdByPath;
    static const char *const sqlUpsertApp;
    static const char *const sqlUpdateApp;
    static const char *const sqlUpdateAppName;
    static const char *const sqlDeleteApp;
    static const char *const sqlInsertAppRule;
    static const char *const sqlDeleteAppRules;
    static const char *const sqlInsertAppAlert;
    static const char *const sqlDeleteAppAlert;
    static const char *const sqlSelectAppAlertIds;
    static const char *const sqlDeleteAppAlerts;
    static const char *const sqlUpdateAppBlocked;
    static const char *const sqlUpdateAppTimer;
    static const char *const sqlUpdateAppGroups;
    static const char *const sqlUpdateAppProxy;
    static const char *const sqlUpdateAppBind;
};

#endif // CONFAPPSQL_H
