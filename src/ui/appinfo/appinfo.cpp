#include "appinfo.h"

#include <conf/app.h>
#include <util/dateutil.h>
#include <util/fileutil.h>

#include "appinfoutil.h"

namespace {

inline constexpr int SIGN_CHECK_VALID_SECS = 60 * 60; // 1 hour

}

QString AppInfo::filePath(const QString &appPath) const
{
    return !altPath.isEmpty() ? altPath : appPath;
}

QString AppInfo::productText() const
{
    return productName.isEmpty() ? QString() : productName + ' ' + productVersion;
}

Publisher AppInfo::signPublisher() const
{
    if (!isSignValid())
        return {};

    return {
        .signer = signer,
        .name = signerName,
        .subject = signerSubject,
        .roots = { Publisher::rootText(signerRoot) },
    };
}

AppFileSnapshot AppInfo::fileSnapshot() const
{
    const bool isSignerValid = isSignValid();

    return {
        .signStatus = signStatus,
        .version = productVersion,
        .signer = isSignerValid ? signer : QString(),
        .signerRoot = isSignerValid ? Publisher::rootText(signerRoot) : QString(),
        .subject = signerSubject,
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
    if (!appFileKey.hasUsn()) {
        if (checkFileModified(appPath))
            return true;

        if (!fileExists)
            return false;
    }

    return !appFileKey.isSameContent(fileKey);
}

// The file's catalog or root certificate may be installed after the check; a failed check is
// repeated at once
bool AppInfo::isSignOutdated() const
{
    switch (signStatus) {
    case SignUnsigned:
    case SignInvalid:
    case SignUntrusted: {
        const qint64 secs = signCheckTime.secsTo(DateUtil::now());

        return secs < 0 || secs >= SIGN_CHECK_VALID_SECS; // < 0: the clock is set back
    }
    case SignNone:
    case SignError:
        return true;
    default:
        return false;
    }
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

QString AppInfo::overwrittenFileText()
{
    return tr("On a drive without the NTFS change journal (e.g. a USB flash drive),\n"
              "an overwritten file of the same size and modification time isn't noticed.");
}
