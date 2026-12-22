#ifndef CONTROLCOMMANDBLOCK_H
#define CONTROLCOMMANDBLOCK_H

#include "controlcommandbase.h"

class ControlCommandBlock : public ControlCommandBase
{
public:
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
    bool isReadOnly(const QVariantList &args) const override;
};

#endif // CONTROLCOMMANDBLOCK_H
