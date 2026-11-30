#ifndef ICONSETTINGS_H
#define ICONSETTINGS_H

#include <util/ini/settings.h>
#include <util/ioc/iocservice.h>

#include "iniicon.h"

class IconSettings : public Settings, public IocService
{
    Q_OBJECT

public:
    explicit IconSettings(QObject *parent = nullptr);

    IniIcon &iniIcon() { return m_iniIcon; }
    const IniIcon &iniIcon() const { return m_iniIcon; }

    void setUp() override;

private:
    IniIcon m_iniIcon;
};

#endif // ICONSETTINGS_H
