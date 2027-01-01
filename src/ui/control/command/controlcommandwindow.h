#ifndef CONTROLCOMMANDWINDOW_H
#define CONTROLCOMMANDWINDOW_H

#include "controlcommandbase.h"

class ControlCommandWindow : public ControlCommandBase
{
public:
    ControlCommandHelp help() const override;
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;

    bool needsWindows(const QVariantList & /*args*/) const override { return true; }
    bool supportsJson() const override { return false; }
    bool isAlwaysAllowed(const QVariantList &args) const override;
};

#endif // CONTROLCOMMANDWINDOW_H
