#include "inioptions.h"

#include <control/control_types.h>

namespace {

int parseCmdLineMode(const QVariant &value)
{
    bool ok = false;
    const int mode = value.toInt(&ok);

    // An unknown mode must not allow more than the known ones
    const bool isValid = ok && mode >= 0 && mode < Control::CmdLineModeCount;

    return isValid ? mode : Control::CmdLineDisabled;
}

}

IniOptions::IniOptions(Settings *settings) : MapSettings(settings) { }

void IniOptions::saveInitialAutoLearnSeconds(int v)
{
    if (initialAutoLearnSeconds() == v)
        return;

    setInitialAutoLearnSeconds(v);
    saveAndClear();
}

int IniOptions::cmdLineMode() const
{
    // Read without a default: the first read's default would be cached
    const QVariant mode = value("protect/cmdLineMode");
    if (!mode.isNull()) {
        return parseCmdLineMode(mode);
    }

    // COMPAT: v3.22.5: "Disable command line management"
    return valueBool("protect/disableCmdLine") ? Control::CmdLineDisabled : Control::CmdLineFull;
}
