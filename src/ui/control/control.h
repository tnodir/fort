#ifndef CONTROL_H
#define CONTROL_H

#include <QDebug>

#include "control_types.h"

namespace Control {

// The client's own command, not one of the running instance
inline constexpr char helpCommandName[] = "help";

// The name in the command line, empty for the RPC's commands
const char *commandName(Command cmd);
Command commandByName(const QString &name);

// The name in the JSON of an error
const char *errorCodeName(ErrorCode errorCode);

RpcManager managerByCommand(Command cmd);

bool commandRequiresValidation(Command cmd);

QDebug operator<<(QDebug debug, Command cmd);
QDebug operator<<(QDebug debug, RpcManager rpcManager);

}

#endif // CONTROL_H
