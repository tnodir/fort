#ifndef CONTROLCOMMANDGRAPH_H
#define CONTROLCOMMANDGRAPH_H

#include "controlcommandbase.h"

class ControlCommandGraph : public ControlCommandBase
{
public:
    ControlCommandHelp help() const override;
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;

    bool needsWindows(const QVariantList & /*args*/) const override { return true; }
    bool isAlwaysAllowed(const QVariantList & /*args*/) const override { return true; }
};

#endif // CONTROLCOMMANDGRAPH_H
