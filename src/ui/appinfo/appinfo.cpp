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

// The preset publisher's certificate chaining to another root doesn't make the file its
AppFileSnapshot AppInfo::fileSnapshot() const
{
    const bool isSignerValid = isSignValid() && Publisher::isSignerRootAllowed(signer, signerRoot);

    return {
        .signStatus = signStatus,
        .version = productVersion,
        .signer = isSignerValid ? signer : QString(),
        .subject = signerSubject,
        .hash = fileHash,
    };
}

bool AppInfo::checkFileModified(const QString &appPath)
{
    const auto appFileModTime = AppInfoUtil::fileModTime(filePath(appPath), fileExists);

    return appFileModTime.isValid() && appFileModTime != fileModTime;
}

bool AppInfo::checkFileChanged(const QString &appPath, bool trustModTime)
{
    if (FileUtil::isSystemApp(appPath))
        return false;

    const AppFileKey appFileKey = AppInfoUtil::fileKey(filePath(appPath));
    if (appFileKey.hasUsn())
        return !appFileKey.isSameContent(fileKey);

    // A file without USN (FAT, a volume without the journal) is taken as unchanged by its
    // modification time and size, if they are trusted
    if (checkFileModified(appPath))
        return true;

    return fileExists && (!trustModTime || appFileKey.size != fileKey.size);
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
