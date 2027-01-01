#ifndef CONTROLCOMMANDTRAFFIC_H
#define CONTROLCOMMANDTRAFFIC_H

#include "controlcommandbase.h"

class ControlCommandTraffic : public ControlCommandBase
{
public:
    ControlCommandHelp help() const override;
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
    bool isReadOnly(const QVariantList &args) const override;
};

#endif // CONTROLCOMMANDTRAFFIC_H
