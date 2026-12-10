#ifndef CONFAPPSQL_H
#define CONFAPPSQL_H

class ConfAppSql
{
public:
    static const char *const sqlSelectAppById;
    static const char *const sqlSelectApps;
    static const char *const sqlSelectAppsToPurge;
    static const char *const sqlSelectAppsWithParked;
    static const char *const sqlSelectMinEndApp;
    static const char *const sqlSelectMaxAlertAppId;
    static const char *const sqlSelectEndedApps;
    static const char *const sqlSelectAppIdByPath;
    static const char *const sqlSelectAppPathById;
    static const char *const sqlSelectCheckFileAppPaths;
    static const char *const sqlSelectAppFile;
    static const char *const sqlSelectAppFilePaths;
    static const char *const sqlSelectPublishers;
    static const char *const sqlSelectPublisherIdBySigner;
    static const char *const sqlSelectPublisherNameById;
    static const char *const sqlInsertPublisher;
    static const char *const sqlDeleteUnusedPublisher;
    static const char *const sqlSelectPublisherAppIds;
    static const char *const sqlSelectPresetAppIds;
    static const char *const sqlUpsertApp;
    static const char *const sqlUpdateApp;
    static const char *const sqlUpdateAppName;
    static const char *const sqlUpdateAppPresetCode;
    static const char *const sqlUpsertAppFile;
    static const char *const sqlDeleteAppFile;
    static const char *const sqlDeleteOtherAppFiles;
    static const char *const sqlDeleteAppFiles;
    static const char *const sqlDeleteApp;
    static const char *const sqlInsertAppRule;
    static const char *const sqlDeleteAppRules;
    static const char *const sqlInsertAppAlert;
    static const char *const sqlDeleteAppAlert;
    static const char *const sqlSelectAppAlertIds;
    static const char *const sqlDeleteAppAlerts;
    static const char *const sqlUpdateAppBlocked;
    static const char *const sqlUpdateAppTimer;
};

#endif // CONFAPPSQL_H
