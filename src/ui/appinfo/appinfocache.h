#ifndef APPINFOCACHE_H
#define APPINFOCACHE_H

#include <QCache>
#include <QObject>
#include <QSet>

#include <util/ioc/iocservice.h>
#include <util/triggertimer.h>

#include "appinfo.h"

class AppInfoCache : public QObject, public IocService
{
    Q_OBJECT

public:
    explicit AppInfoCache(QObject *parent = nullptr);

    void setUp() override;
    void tearDown() override;

    virtual QString appName(const QString &appPath);

    QIcon appIcon(const QString &appPath, const QString &nullIconPath = QString());
    QIcon fileIcon(const QString &filePath);

    bool appFileExists(const QString &appPath);

    // Of the cache or the DB: the file, which may be unavailable, isn't accessed nor looked up
    QString storedAppName(const QString &appPath);
    QIcon storedAppIcon(const QString &appPath);

    AppInfo appInfo(const QString &appPath, bool withSign = false);
    // Returns true, when the file's info is looked up: the cached one is of its former content or
    // its signature is verified. With the signature: also when it isn't verified yet, i.e. once,
    // so it may be called on cacheChanged.
    bool lookupAppInfo(const QString &appPath, AppInfo &appInfo, bool withSign = false);

    // Verifies the file's signature, an outdated one again. Not to be called on cacheChanged: a
    // failed check is outdated at once.
    void lookupSignInfo(const QString &appPath);

signals:
    void cacheChanged();

private slots:
    void handleFinishedInfoLookup(const QString &appPath, const AppInfo &info, bool withSign);
    void handleFinishedIconLookup(const QString &appPath, const QImage &image);
    void handleLostLookups();

private:
    static bool findAppIcon(const QString &appPath, QIcon &icon);

    AppInfo storedAppInfo(const QString &appPath) const;

    void appInfoCached(const QString &appPath, AppInfo &info, bool &lookupRequired);

    bool startLookup(const QString &appPath, bool withSign);

    void updateCachedIcon(const QString &appPath, const AppInfo &info);

    void emitCacheChanged();

private:
    QSet<QString> m_signLookupPaths;

    QCache<QString, AppInfo> m_cache;

    TriggerTimer m_triggerTimer;
};

#endif // APPINFOCACHE_H
