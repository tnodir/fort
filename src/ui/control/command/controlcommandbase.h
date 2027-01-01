#ifndef CONTROLCOMMANDBASE_H
#define CONTROLCOMMANDBASE_H

#include <control/control_types.h>

#include "controlcommandhelp.h"

class ControlCommandBase
{
public:
    enum ClientFileArg : qint8 {
        ClientFileNone = 0,
        ClientFileRead,
        ClientFileWrite,
        ClientFileWriteData, // the result's text is the file's data in Base64
    };

    // Client: Prepare the arguments, post the command and process its result
    virtual bool processCommandClient(
            Control::Command command, QVariantList &args, ProcessCommandResult &r) const;

    virtual ControlCommandHelp help() const = 0;

    // The error result of the invalid arguments; returns false
    bool setUsageResult(ProcessCommandResult &r) const;

    // The arguments are valid, else the usage or the invalid one
    virtual bool checkArgs(const QVariantList &args, ProcessCommandResult &r) const = 0;

    // Runs the allowed command with the arguments checked by checkArgs()
    virtual bool processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const = 0;

    // The command works with the windows or their settings, which the service has none of
    virtual bool needsWindows(const QVariantList & /*args*/) const { return false; }

    // The command is allowed in any mode of the command line and without the password
    virtual bool isAlwaysAllowed(const QVariantList & /*args*/) const { return false; }

    // The command only reads: it changes nothing and shows no windows
    virtual bool isReadOnly(const QVariantList & /*args*/) const { return false; }

    // The command's result can be a JSON
    virtual bool supportsJson() const { return true; }

    // Client: The msecs of ControlWorker::waitResult() for the command's result
    virtual int resultWaitMsecs(const QVariantList &args) const;

protected:
    // The command's action is "report"
    static bool isReportAction(const QVariantList &args);

    // Client: Read or write the files of the user
    virtual bool prepareClientArgs(QVariantList &args, ProcessCommandResult &r) const;
    virtual bool processClientResult(const QVariantList &args, ProcessCommandResult &r) const;

    // Client: The <file-path> argument's file to send its text instead of the path,
    // or to write the result's text to
    virtual ClientFileArg clientFileArg(const QVariantList & /*args*/) const
    {
        return ClientFileNone;
    }
};

#endif // CONTROLCOMMANDBASE_H
