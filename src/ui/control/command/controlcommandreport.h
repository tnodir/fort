#ifndef CONTROLCOMMANDREPORT_H
#define CONTROLCOMMANDREPORT_H

#include "controlcommandbase.h"

class ControlCommandReport : public ControlCommandBase
{
public:
    ControlCommandHelp help() const override;
    bool processCommandClient(
            Control::Command command, QVariantList &args, ProcessCommandResult &r) const override;

    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;

    int resultWaitMsecs(const QVariantList &args) const override;

protected:
    bool processClientResult(const QVariantList &args, ProcessCommandResult &r) const override;
};

#endif // CONTROLCOMMANDREPORT_H
