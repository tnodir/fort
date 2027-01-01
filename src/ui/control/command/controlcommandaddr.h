#ifndef CONTROLCOMMANDADDR_H
#define CONTROLCOMMANDADDR_H

#include "controlcommandbase.h"

class ControlCommandAddr : public ControlCommandBase
{
public:
    ControlCommandHelp help() const override;
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
    bool isReadOnly(const QVariantList &args) const override;

protected:
    ClientFileArg clientFileArg(const QVariantList &args) const override;
};

#endif // CONTROLCOMMANDADDR_H
