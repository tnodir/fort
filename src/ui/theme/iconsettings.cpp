#include "iconsettings.h"

IconSettings::IconSettings(QObject *parent) : Settings(parent), m_iniIcon(this) { }

void IconSettings::setUp()
{
    setupIni(IniIcon::iconsDir() + "/icons.ini");
}
