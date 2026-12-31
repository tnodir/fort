#include "appinfocache.h"

#include <QIcon>
#include <QImage>

#include <fortglobal.h>
#include <util/fileutil.h>
#include <util/iconcache.h>

#include "appinfomanager.h"

using namespace Fort;

namespace {

const char *const defaultAppIconPath = ":/icons/application-window-96.png";

bool hasSignature(const QString &appPath, const AppInfo &appInfo)
{
    return appInfo.fileExists && !FileUtil::isSystemApp(appPath);
}

// Not looked up endlessly: the read file's info gets a status by its lookup with the signature
bool isSignMissed(const QString &appPath, const AppInfo &appInfo)
{
    return appInfo.isValid() && !appInfo.isSignChecked() && hasSignature(appPath, appInfo);
}

bool isLookupRequired(const QString &appPath, AppInfo &appInfo, bool withSign)
{
    if (appInfo.isValid() && appInfo.checkFileModified(appPath))
        return true;

    return withSign && isSignMissed(appPath, appInfo);
}

}

AppInfoCache::AppInfoCache(QObject *parent) : QObject(parent), m_cache(1000)
{
    connect(&m_triggerTimer, &QTimer::timeout, this, &AppInfoCache::cacheChanged);
}

void AppInfoCache::setUp()
{
    auto appInfoManager = Fort::dependency<AppInfoManager>();

    connect(appInfoManager, &AppInfoManager::lookupInfoFinished, this,
            &AppInfoCache::handleFinishedInfoLookup);
    connect(appInfoManager, &AppInfoManager::lookupIconFinished, this,
            &AppInfoCache::handleFinishedIconLookup);
    connect(appInfoManager, &AppInfoManager::lookupsLost, this, &AppInfoCache::handleLostLookups);
}

void AppInfoCache::tearDown()
{
    appInfoManager()->disconnect(this);
}

QString AppInfoCache::appName(const QString &appPath)
{
    AppInfo appInfo = this->appInfo(appPath);
    if (!appInfo.isValid()) {
        // The signature's check reads the whole file: it's done by the lookup
        appInfoManager()->loadInfoFromFs(appPath, appInfo, /*withSign=*/false);
    }
    return appInfo.fileDescription;
}

QIcon AppInfoCache::appIcon(const QString &appPath, const QString &nullIconPath)
{
    QIcon icon;
    if (findAppIcon(appPath, icon))
        return icon;

    const auto info = appInfo(appPath);
    if (info.isValid()) {
        appInfoManager()->lookupAppIcon(appPath, info.iconId);
    }

    icon = IconCache::icon(!nullIconPath.isEmpty() ? nullIconPath : defaultAppIconPath);

    IconCache::insert(appPath, icon);

    return icon;
}

QIcon AppInfoCache::fileIcon(const QString &filePath)
{
    if (filePath.endsWith(".exe", Qt::CaseInsensitive)) {
        return appIcon(FileUtil::normalizePath(filePath));
    }

    return IconCache::icon(filePath);
}

bool AppInfoCache::appFileExists(const QString &appPath)
{
    const auto info = appInfo(appPath);

    return info.fileExists;
}

QString AppInfoCache::storedAppName(const QString &appPath)
{
    if (FileUtil::isSystemApp(appPath)) {
        return FileUtil::systemAppDescription();
    }

    const QString appName = storedAppInfo(appPath).fileDescription;

    return !appName.isEmpty() ? appName : FileUtil::fileName(appPath);
}

QIcon AppInfoCache::storedAppIcon(const QString &appPath)
{
    QIcon icon;
    if (findAppIcon(appPath, icon))
        return icon;

    const auto info = storedAppInfo(appPath);
    if (info.isValid()) {
        appInfoManager()->lookupAppIcon(appPath, info.iconId);
    }

    // Not cached: appIcon() is to look up the file yet
    return IconCache::icon(defaultAppIconPath);
}

AppInfo AppInfoCache::appInfo(const QString &appPath, bool withSign)
{
    AppInfo appInfo;
    lookupAppInfo(appPath, appInfo, withSign);

    appInfo.isSignLookedUp = m_signLookupPaths.contains(appPath) && hasSignature(appPath, appInfo);

    return appInfo;
}

bool AppInfoCache::lookupAppInfo(const QString &appPath, AppInfo &appInfo, bool withSign)
{
    if (appPath.isEmpty())
        return false;

    bool lookupRequired;

    appInfoCached(appPath, appInfo, lookupRequired);

    if (m_signLookupPaths.contains(appPath))
        return true;

    if (!lookupRequired) {
        lookupRequired = isLookupRequired(appPath, appInfo, withSign);
    }

    if (!(lookupRequired && appInfo.fileExists))
        return false;

    return startLookup(appPath, withSign);
}

void AppInfoCache::lookupSignInfo(const QString &appPath)
{
    if (appPath.isEmpty())
        return;

    m_signLookupPaths.remove(appPath); // its lookup may be lost

    AppInfo appInfo;
    bool lookupRequired;

    appInfoCached(appPath, appInfo, lookupRequired);

    if (!lookupRequired) {
        lookupRequired = isLookupRequired(appPath, appInfo, /*withSign=*/true);
    }

    // The info may be looked up without the signature now
    if (!lookupRequired) {
        lookupRequired = hasSignature(appPath, appInfo) && appInfo.isSignOutdated();
    }

    if (lookupRequired && appInfo.fileExists) {
        startLookup(appPath, /*withSign=*/true);
    }
}

bool AppInfoCache::startLookup(const QString &appPath, bool withSign)
{
    if (!appInfoManager()->lookupAppInfo(appPath, withSign))
        return false;

    // Only now: the Service's reconnect by the lookup itself drops the former ones
    if (withSign) {
        m_signLookupPaths.insert(appPath);
    }

    return true;
}

void AppInfoCache::handleFinishedInfoLookup(
        const QString &appPath, const AppInfo &info, bool withSign)
{
    if (withSign) {
        m_signLookupPaths.remove(appPath);
    }

    AppInfo *appInfo = m_cache.object(appPath);
    if (!appInfo)
        return;

    *appInfo = info;

    updateCachedIcon(appPath, info);

    emitCacheChanged();
}

// The shown icon stays, till the info's one is loaded: the default one doesn't blink instead
void AppInfoCache::updateCachedIcon(const QString &appPath, const AppInfo &info)
{
    QIcon icon;
    if (info.isValid() && IconCache::find(appPath, icon)) {
        appInfoManager()->lookupAppIcon(appPath, info.iconId);
    } else {
        IconCache::remove(appPath);
    }
}

// The windows look up the paths again, by the infos saved meanwhile
void AppInfoCache::handleLostLookups()
{
    for (const QString &appPath : std::as_const(m_signLookupPaths)) {
        m_cache.remove(appPath);
    }

    m_signLookupPaths.clear();

    emitCacheChanged();
}

void AppInfoCache::handleFinishedIconLookup(const QString &appPath, const QImage &image)
{
    if (image.isNull())
        return;

    const QPixmap pixmap = QPixmap::fromImage(image);

    IconCache::insert(appPath, pixmap); // update cached icon

    emitCacheChanged();
}

bool AppInfoCache::findAppIcon(const QString &appPath, QIcon &icon)
{
    if (FileUtil::isSystemApp(appPath)) {
        icon = IconCache::icon(":/icons/windows-48.png");
        return true;
    }

    return IconCache::find(appPath, icon);
}

// The DB's one isn't cached: appInfo() is to look up the file yet
AppInfo AppInfoCache::storedAppInfo(const QString &appPath) const
{
    const AppInfo *cachedInfo = m_cache.object(appPath);
    if (cachedInfo) {
        return *cachedInfo;
    }

    AppInfo info;
    appInfoManager()->loadInfoFromDb(appPath, info);

    return info;
}

void AppInfoCache::appInfoCached(const QString &appPath, AppInfo &info, bool &lookupRequired)
{
    AppInfo *cachedInfo = m_cache.object(appPath);

    if (cachedInfo) {
        lookupRequired = false;

        info = *cachedInfo;
    } else {
        lookupRequired = !appInfoManager()->loadInfoFromDb(appPath, info);

        cachedInfo = new AppInfo();

        if (!lookupRequired) {
            *cachedInfo = info;
        }

        m_cache.insert(appPath, cachedInfo, /*cost=*/1);
        /* cachedInfo may be deleted */
    }
}

void AppInfoCache::emitCacheChanged()
{
    m_triggerTimer.startTrigger();
}
