#include "publisher.h"

#include <util/fileutil.h>

namespace {

// The tools running others' code (LOLBins)
inline constexpr const char *excludedFileNames[] = { "bitsadmin.exe", "certutil.exe", "cscript.exe",
    "installutil.exe", "msbuild.exe", "mshta.exe", "powershell.exe", "pwsh.exe", "regsvr32.exe",
    "rundll32.exe", "wscript.exe" };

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
