#ifndef CONTROLCOMMANDPROG_H
#define CONTROLCOMMANDPROG_H

#include "controlcommandbase.h"

class ControlCommandProg : public ControlCommandBase
{
public:
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;

    bool needsWindows(const QVariantList &args) const override;
    bool isReadOnly(const QVariantList &args) const override;
    bool supportsJson(const QVariantList &args) const override;

protected:
    bool prepareClientArgs(QVariantList &args, ProcessCommandResult &r) const override;

    ClientFileArg clientFileArg(const QVariantList &args) const override;
};

#endif // CONTROLCOMMANDPROG_H
