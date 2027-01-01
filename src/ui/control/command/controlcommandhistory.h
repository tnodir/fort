#ifndef CONTROLCOMMANDHISTORY_H
#define CONTROLCOMMANDHISTORY_H

#include "controlcommandbase.h"

class ControlCommandHistory : public ControlCommandBase
{
public:
    ControlCommandHelp help() const override;
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;

    int resultWaitMsecs(const QVariantList &args) const override;
};

#endif // CONTROLCOMMANDHISTORY_H
