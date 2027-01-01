#ifndef CONTROLCOMMANDUTIL_H
#define CONTROLCOMMANDUTIL_H

#include <QStringList>
#include <QVariant>

#include <control/control_types.h>

class Rule;

class ControlCommandUtil
{
public:
    // The command's error result, e.g. of its object not found; returns false
    static bool setErrorResult(ProcessCommandResult &r, Control::ErrorCode errorCode,
            const QString &errorMessage, const QString &hint = {});

    // The error result of the failed action
    static bool checkActionResult(ProcessCommandResult &r, bool ok, const char *errorMessage);

    // The command has failed or reports an error by its own exit code
    static bool isErrorResult(const ProcessCommandResult &r, bool ok);

    // The result's values sent to the client and back
    static QVariantList resultToVariants(const ProcessCommandResult &r);
    static void resultFromVariants(ProcessCommandResult &r, const QVariantList &args);

    // Client: The error as a text with its hint, with its exit code:
    // the not found one's true and CommandResultError, else the command's ok
    static bool setTextErrorResult(ProcessCommandResult &r, bool ok);

    // Client: The error as a JSON object with its exit code:
    // the not found one's true and CommandResultError, else false
    static bool setJsonErrorResult(ProcessCommandResult &r);

    // Client: The command's success as a JSON, without the exit code of a reported state
    static void setJsonOkResult(ProcessCommandResult &r);

    // Client: Ask the running instance for a JSON result
    static void appendJsonArg(QVariantList &args);
    // Remove the client's argument of appendJsonArg(), if any
    static bool takeJsonArg(QVariantList &args);

    // The result's text, or its fields as a JSON object
    static bool setTextResult(
            ProcessCommandResult &r, const QString &text, const QVariantMap &fields);

    // The result of the object's fields: a text of "key=value" pairs or a JSON object
    static bool setObjectResult(ProcessCommandResult &r, const QVariantMap &fields);

    // The report command's result: the state's name and its index as the exit code,
    // the details are of the JSON only
    static bool setReportResult(ProcessCommandResult &r, int stateIndex, const QString &stateName,
            const QVariantMap &details = {});

    // The add command's result: the added object's id
    static bool setIdResult(ProcessCommandResult &r, qint64 id);

    // The list command's result: a line per object or a JSON array,
    // else the error of a failed walk
    static bool setListResult(ProcessCommandResult &r, bool ok, const QVariantList &objects);

    // The list command's result by the objects' walk and an object's fields
    template<class WalkFunc, class FieldsFunc>
    static bool listObjects(ProcessCommandResult &r, const WalkFunc &walk, const FieldsFunc &fields)
    {
        QVariantList objects;

        const bool ok = walk([&](const auto &object) {
            objects.append(fields(object));
            return true;
        });

        return setListResult(r, ok, objects);
    }

    // The command is allowed by the command line's mode and the password.
    // The password is checked temporarily: unchecked after the command by its manager
    static bool checkCommandActionPassword(const ProcessCommandArgs &p, ProcessCommandResult &r);

    static void uncheckCommandActionPassword();

    // Set the fields by the "key=value" arguments from the index:
    // the keys and the values' types are of the fields;
    // a list is of the ids of a mask, 1-32, or the objects' names, separated by commas
    static bool parseFieldArgs(
            const QVariantList &args, int index, QVariantMap &fields, ProcessCommandResult &r);

    // The argument is "key=value" of the fields' key
    static bool isFieldArg(const QString &arg, const QVariantMap &fields);

    // The error message of the field's invalid value
    static QString invalidValueText(const QString &key, const QString &text);

    // The field's value index in the names, -1 when invalid
    static int nameIndex(const QVariantMap &fields, const QString &key, const QStringList &names,
            ProcessCommandResult &r);

    // The ids of a mask, 1-32, separated by commas
    static bool parseIds(const QString &text, QVariant &ids);
    static QString idsText(const QVariant &ids);

    // The mask's ids as a list
    static QVariant maskIds(quint32 mask);
    static quint32 idsMask(const QVariant &ids);

    // The text on one line: its backslashes doubled, its line breaks and tabs as \r, \n and \t
    static QString escapedText(QString text);

    // The "key=value" pairs separated by spaces, the booleans as 0 or 1,
    // a text with white spaces or quotes in quotes, its quotes doubled, escaped by escapedText()
    static QString fieldsToText(const QVariantMap &fields);

    // The fields' text with every text escaped by escapedText(), quoted or not
    static QString escapedFieldsToText(const QVariantMap &fields);

    // The command as in the command line, to show it to the user: the invisible characters and
    // the ones changing the text's direction are replaced with <U+XXXX>
    static QString commandText(Control::Command command, const QVariantList &args);

    // Client: The absolute path of the user's path, relative to the working directory
    static QString clientFilePath(const QString &path);

    // Client: Convert the program's path of the user's network drive, which the Service doesn't see
    static void convertClientAppPathArg(QVariantList &args, int index);

    // Client: Replace the <file-path> argument with its file's text, "-" is the standard input
    static bool readClientFileArg(QVariantList &args, ProcessCommandResult &r);

    // Client: Write the result's text, or its data in Base64, to the <file-path> argument's file
    static bool writeClientFileArg(
            const QVariantList &args, ProcessCommandResult &r, bool isBase64Data);

    // The connection's reason, Rule and Zone with their names
    static QVariantMap reasonFields(int reason, quint16 ruleId, quint8 zoneId);

    // The rule of the unique name
    static bool findRuleByName(const QString &ruleName, Rule &rule, ProcessCommandResult &r);

    // The empty name is of no rule, 0
    static bool findRuleIdByName(const QString &ruleName, quint16 &ruleId, ProcessCommandResult &r);

    // The Proxy of the id exists
    static bool proxyExists(uint proxyId);

    // Sync with enum FirewallConf::BlockTrafficType
    static QStringList blockTrafficNames();

    // Sync with enum FirewallConf::FilterMode
    static QStringList filterModeNames();
};

#endif // CONTROLCOMMANDUTIL_H
