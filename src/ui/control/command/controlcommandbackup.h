#ifndef CONTROLCOMMANDBACKUP_H
#define CONTROLCOMMANDBACKUP_H

#include "controlcommandbase.h"

class ControlCommandBackup : public ControlCommandBase
{
public:
    ControlCommandHelp help() const override;
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;

    bool needsWindows(const QVariantList & /*args*/) const override { return true; }

    int resultWaitMsecs(const QVariantList &args) const override;

protected:
    bool prepareClientArgs(QVariantList &args, ProcessCommandResult &r) const override;
};

#endif // CONTROLCOMMANDBACKUP_H
