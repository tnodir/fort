#ifndef APPINFOMANAGER_H
#define APPINFOMANAGER_H

#include <QMutex>
#include <QVector>

#include <sqlite/sqliteutilbase.h>

#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>
#include <util/triggertimer.h>
#include <util/worker/workermanager.h>

#include "appinfo.h"

class AppInfoManager : public WorkerManager, public IocService, public SqliteUtilBase
{
    Q_OBJECT

public:
    explicit AppInfoManager(
            const QString &filePath, QObject *parent = nullptr, quint32 openFlags = 0);
    CLASS_DELETE_COPY_MOVE(AppInfoManager)

    SqliteDb *sqliteDb() const { return m_sqliteDb.data(); }

    void setUp() override;

    // From the DB, or from the file when it's changed; the file's info is saved to the DB
    void loadAppInfo(const QString &appPath, AppInfo &appInfo, bool trustModTime = true);

    bool loadInfoFromFs(const QString &appPath, AppInfo &appInfo, bool withSign = true);

    bool loadInfoFromDb(const QString &appPath, AppInfo &appInfo);
    // From the DB while it's of the file's current content: the file isn't read
    bool loadFreshInfoFromDb(const QString &appPath, AppInfo &appInfo);

    QImage loadIconFromDb(qint64 iconId);

    void deleteOldApps(int limitCount);

    void optimizeDb();

signals:
    void lookupInfoFinished(const QString &appPath, const AppInfo &appInfo);
    void lookupInfoUrgentFinished(const QString &appPath, const AppInfo &appInfo);
    void lookupIconFinished(const QString &appPath, const QImage &image);

public slots:
    virtual void lookupAppInfo(const QString &appPath);
    virtual void lookupAppInfoUrgent(const QString &appPath);
    void lookupAppIcon(const QString &appPath, qint64 iconId);

    void checkLookupInfoFinished(const QString &appPath);

protected:
    WorkerObject *createWorker() override;

private:
    QImage loadIconFromFs(const QString &appPath, const AppInfo &appInfo);

    bool setupDb();

    bool saveToDb(const QString &appPath, AppInfo &appInfo, const QImage &appIcon);
    void deleteAppInfo(const QString &appPath, const AppInfo &appInfo);

    void saveAppIcon(const QImage &appIcon, QVariant &iconId, bool &ok);
    void saveAppInfo(
            const QString &appPath, const AppInfo &appInfo, const QVariant &iconId, bool &ok);

    void emitAppsPurge();
    void purgeApps();

    void getOldAppsAndIcons(
            QStringList &appPaths, QHash<qint64, int> &iconIds, int limitCount) const;
    void deleteAppsAndIcons(const QStringList &appPaths, const QHash<qint64, int> &iconIds);

    void deleteIcons(const QHash<qint64, int> &iconIds, bool &ok);
    void deleteIcon(qint64 iconId, int deleteCount, bool &ok);

    void deleteApps(const QStringList &appPaths, bool &ok);
    void deleteApp(const QString &appPath, bool &ok);

private:
    TriggerTimer m_appsPurgeTimer;

    SqliteDbPtr m_sqliteDb;
    QMutex m_mutex;
};

#endif // APPINFOMANAGER_H
