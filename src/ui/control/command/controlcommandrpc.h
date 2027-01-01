#ifndef CONTROLCOMMANDRPC_H
#define CONTROLCOMMANDRPC_H

#include "controlcommandbase.h"

class ControlCommandRpc : public ControlCommandBase
{
public:
    ControlCommandHelp help() const override { return {}; }
    bool checkArgs(const QVariantList & /*args*/, ProcessCommandResult & /*r*/) const override
    {
        return true;
    }
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;

    // The RPC checks the client itself
    bool isAlwaysAllowed(const QVariantList & /*args*/) const override { return true; }
};

#endif // CONTROLCOMMANDRPC_H
