#ifndef INIICON_H
#define INIICON_H

#include <util/ini/mapsettings.h>

class IniIcon : public MapSettings
{
public:
    explicit IniIcon(Settings *settings = nullptr);

    QString iconPath(const QString &key, const QString &defaultPath) const;

    static QString iconsDir();
};

#endif // INIICON_H
