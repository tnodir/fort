#ifndef CONTROLCOMMANDSIMULATE_H
#define CONTROLCOMMANDSIMULATE_H

#include "controlcommandbase.h"

class ControlCommandSimulate : public ControlCommandBase
{
public:
    ControlCommandHelp help() const override;
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;

protected:
    bool prepareClientArgs(QVariantList &args, ProcessCommandResult &r) const override;
};

#endif // CONTROLCOMMANDSIMULATE_H
