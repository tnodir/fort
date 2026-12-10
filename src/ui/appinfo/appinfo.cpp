#include "appinfo.h"

#include <util/fileutil.h>

#include "appinfoutil.h"

QString AppInfo::filePath(const QString &appPath) const
{
    return !altPath.isEmpty() ? altPath : appPath;
}

bool AppInfo::checkFileModified(const QString &appPath)
{
    const auto appFileModTime = AppInfoUtil::fileModTime(filePath(appPath), fileExists);

    return appFileModTime.isValid() && appFileModTime != fileModTime;
}

bool AppInfo::checkFileChanged(const QString &appPath)
{
    if (FileUtil::isSystemApp(appPath))
        return false;

    const AppFileKey appFileKey = AppInfoUtil::fileKey(filePath(appPath));
    if (!appFileKey.hasUsn()) {
        if (checkFileModified(appPath))
            return true;

        if (!fileExists)
            return false;
    }

    return !appFileKey.isSameContent(fileKey);
}

QString AppInfo::signStatusText(SignStatus signStatus)
{
    const QStringList list = {
        QString(),
        tr("Unsigned"),
        tr("Valid Signature"),
        tr("Invalid Signature"),
        tr("Untrusted Signature"),
        tr("Signature Error"),
    };

    return list.value(signStatus);
}
