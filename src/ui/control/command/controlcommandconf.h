#ifndef CONTROLCOMMANDCONF_H
#define CONTROLCOMMANDCONF_H

#include "controlcommandbase.h"

class ControlCommandConf : public ControlCommandBase
{
public:
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
    bool isReadOnly(const QVariantList &args) const override;
    bool supportsJson(const QVariantList &args) const override;
};

#endif // CONTROLCOMMANDCONF_H
