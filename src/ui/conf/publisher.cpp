#include "publisher.h"

#include <util/fileutil.h>

namespace {

// The tools running others' code (LOLBins)
inline constexpr const char *excludedFileNames[] = { "bitsadmin.exe", "certutil.exe", "cscript.exe",
    "installutil.exe", "msbuild.exe", "mshta.exe", "powershell.exe", "pwsh.exe", "regsvr32.exe",
    "rundll32.exe", "wscript.exe" };

inline constexpr char windowsSigner[] = "CN=Microsoft Windows, O=Microsoft Corporation, C=US";
inline constexpr char windowsName[] = "Microsoft Windows";

// The roots of the Windows files' certificates: another root's certificate of the same subject
// isn't Microsoft's
inline constexpr const char *windowsSignerRoots[] = {
    "3B1EFD3A66EA28B16697394703A72CA340A05BD5", // Microsoft Root Certificate Authority 2010
    "CDD4EEAE6000AC7F40C3802C171E30148030C072", // Microsoft Root Certificate Authority (2001)
};

}

bool Publisher::isExcludedFile(const QString &filePath)
{
    const QString fileName = FileUtil::fileName(filePath);

    for (const char *name : excludedFileNames) {
        if (fileName.compare(QLatin1String(name), Qt::CaseInsensitive) == 0)
            return true;
    }

    return false;
}

bool Publisher::isSignerRootAllowed(const QString &signer, const QByteArray &rootThumbprint)
{
    if (signer != QLatin1String(windowsSigner))
        return true;

    const QByteArray rootHex = rootThumbprint.toHex().toUpper();

    for (const char *root : windowsSignerRoots) {
        if (rootHex == root)
            return true;
    }

    return false;
}

Publisher Publisher::windowsPublisher()
{
    return { .signer = windowsSigner, .name = windowsName };
}
