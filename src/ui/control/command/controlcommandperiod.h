#ifndef CONTROLCOMMANDPERIOD_H
#define CONTROLCOMMANDPERIOD_H

#include "controlcommandbase.h"

class ControlCommandPeriod : public ControlCommandBase
{
public:
    ControlCommandHelp help() const override;
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
};

#endif // CONTROLCOMMANDPERIOD_H
