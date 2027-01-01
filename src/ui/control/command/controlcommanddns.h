#ifndef CONTROLCOMMANDDNS_H
#define CONTROLCOMMANDDNS_H

#include "controlcommandbase.h"

class ControlCommandDns : public ControlCommandBase
{
public:
    ControlCommandHelp help() const override;
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
    bool isReadOnly(const QVariantList &args) const override;

    int resultWaitMsecs(const QVariantList &args) const override;
};

#endif // CONTROLCOMMANDDNS_H
