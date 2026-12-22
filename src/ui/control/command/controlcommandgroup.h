#ifndef CONTROLCOMMANDGROUP_H
#define CONTROLCOMMANDGROUP_H

#include "controlcommandbase.h"

class ControlCommandGroup : public ControlCommandBase
{
public:
    bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const override;
    bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const override;
    bool isReadOnly(const QVariantList &args) const override;
    bool supportsJson(const QVariantList &args) const override;
};

#endif // CONTROLCOMMANDGROUP_H
