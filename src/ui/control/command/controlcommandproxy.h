#ifndef CONTROLCOMMANDPROXY_H
#define CONTROLCOMMANDPROXY_H

#include "controlcommandbase.h"

class ControlCommandProxy : public ControlCommandBase
{
public:
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
};

#endif // CONTROLCOMMANDPROXY_H
