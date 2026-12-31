#ifndef APPINFOMANAGER_H
#define APPINFOMANAGER_H

#include <QMutex>
#include <QScopedPointer>
#include <QSet>
#include <QVector>
#include <QWaitCondition>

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
    ~AppInfoManager() override;
    CLASS_DELETE_COPY_MOVE(AppInfoManager)

    SqliteDb *sqliteDb() const { return m_sqliteDb.data(); }

    void setUp() override;

    // From the DB, or from the file when it's changed; the file's info is saved to the DB.
    // With the signature: it's verified, when it isn't yet or is outdated; the file is hashed.
    // Returns true, when the info isn't the DB's one
    bool loadAppInfo(const QString &appPath, AppInfo &appInfo, bool withSign);

    // As loadAppInfo() without the signature, but with the whole file's SHA-256: empty, when
    // the file can't be read or is changed meanwhile.
    // The file is hashed without locking its path: the other lookups don't wait.
    // Returns the loadAppInfo()'s result: a new hash alone doesn't count
    bool loadContentHash(const QString &appPath, AppInfo &appInfo);

    bool loadInfoFromFs(const QString &appPath, AppInfo &appInfo, bool withSign);

    bool loadInfoFromDb(const QString &appPath, AppInfo &appInfo);
    // From the DB while it's of the file's current content: the file isn't read
    virtual bool loadFreshInfoFromDb(const QString &appPath, AppInfo &appInfo);

    QImage loadIconFromDb(qint64 iconId);

    // Only an answer about the file, while its path's info has the content's hash
    void saveVirusTotalReport(
            const QString &appPath, const QByteArray &contentHash, const VirusTotalReport &report);

    void deleteOldApps(int limitCount);

    void optimizeDb();

signals:
    void lookupInfoFinished(const QString &appPath, const AppInfo &appInfo, bool withSign);
    void lookupInfoUrgentFinished(const QString &appPath, const AppInfo &appInfo);
    void lookupContentHashFinished(const QString &appPath, const QByteArray &contentHash);
    void contentHashLookupsLost(); // the started ones won't be finished
    void lookupIconFinished(const QString &appPath, const QImage &image);
    // The Service is connected again: the ends of the former lookups won't come
    void lookupsLost();

public slots:
    // Without the signature the file isn't hashed.
    // Returns false, when the lookup isn't started: its end won't come
    virtual bool lookupAppInfo(const QString &appPath, bool withSign);
    virtual void lookupAppInfoUrgent(const QString &appPath); // with the signature
    // Returns false, when it isn't started: with an empty errorText, when the service requires
    // the password
    virtual bool lookupContentHash(const QString &appPath, QString *errorText = nullptr);
    void lookupAppIcon(const QString &appPath, qint64 iconId);

    void checkLookupInfoFinished(const QString &appPath, bool withSign);

protected:
    WorkerObject *createWorker() override;

private:
    QImage loadIconFromFs(const QString &appPath, const AppInfo &appInfo);

    void lockPath(const QString &appPath);
    void unlockPath(const QString &appPath);

    bool loadPathInfo(const QString &appPath, AppInfo &appInfo, bool withSign);
    bool loadPathInfoFromDb(const QString &appPath, AppInfo &appInfo);
    bool updateSignInfo(const QString &appPath, AppInfo &appInfo);
    void updateContentHash(const QString &appPath, AppInfo &appInfo);

    bool setupDb();

    bool saveToDb(const QString &appPath, AppInfo &appInfo, const QImage &appIcon);
    void deleteAppInfo(const QString &appPath, const AppInfo &appInfo);

    void saveAppIcon(const QImage &appIcon, QVariant &iconId, bool &ok);
    void saveAppInfo(
            const QString &appPath, const AppInfo &appInfo, const QVariant &iconId, bool &ok);
    void saveSignInfo(const QString &appPath, const AppInfo &appInfo);
    void saveContentHash(const QString &appPath, const AppInfo &appInfo);
    bool updateVirusTotalReport(
            const QString &appPath, const QByteArray &contentHash, const VirusTotalReport &report);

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
    QWaitCondition m_pathUnlocked;
    QSet<QString> m_lockedPaths; // loaded by the workers

    QScopedPointer<WorkerManager> m_urgentManager; // of the urgent lookups
};

#endif // APPINFOMANAGER_H
