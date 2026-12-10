#ifndef INIFILESETTINGS_H
#define INIFILESETTINGS_H

#include <fortsettings.h>

class IniFileSettings : public FortSettings
{
public:
    explicit IniFileSettings(const QString &filePath) { setupIni(filePath); }
};

#endif // INIFILESETTINGS_H
