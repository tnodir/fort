#include "appinfo.h"

#include <conf/app.h>
#include <util/fileutil.h>

#include "appinfoutil.h"

QString AppInfo::filePath(const QString &appPath) const
{
    return !altPath.isEmpty() ? altPath : appPath;
}

Publisher AppInfo::signPublisher() const
{
    if (!isSignValid())
        return {};

    return { .signer = signer, .name = signerName, .subject = signerSubject };
}

AppFileSnapshot AppInfo::fileSnapshot() const
{
    return {
        .version = productVersion,
        .signer = isSignValid() ? signer : QString(),
        .hash = fileHash,
    };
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
    if (appFileKey.isValid())
        return !appFileKey.isSameContent(fileKey);

    // A file without USN (FAT, a volume without the journal) is taken as unchanged by its
    // modification time and size
    if (checkFileModified(appPath))
        return true;

    return fileExists && appFileKey.size != fileKey.size;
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
