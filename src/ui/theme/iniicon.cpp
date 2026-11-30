#include "iniicon.h"

#include <util/fileutil.h>

IniIcon::IniIcon(Settings *settings) : MapSettings(settings) { }

QString IniIcon::iconPath(const QString &key, const QString &defaultPath) const
{
    const QString fileName = valueText(key);
    if (fileName.isEmpty())
        return defaultPath;

    const QString filePath = iconsDir() + '/' + fileName;

    if (!FileUtil::fileExists(filePath))
        return defaultPath;

    return filePath;
}

QString IniIcon::iconsDir()
{
    return FileUtil::appBinLocation() + "/icons";
}
