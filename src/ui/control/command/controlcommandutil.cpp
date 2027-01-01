#include "controlcommandutil.h"

#include <QDir>
#include <QLocalSocket>
#include <QStringList>
#include <QTimer>

#include <algorithm>
#include <functional>

#include <conf/confproxymanager.h>
#include <conf/confrulemanager.h>
#include <conf/confzonemanager.h>
#include <conf/rule.h>
#include <control/control.h>
#include <control/controlworker.h>
#include <fortglobal.h>
#include <fortsettings.h>
#include <manager/windowmanager.h>
#include <model/connlistmodel.h>
#include <qtcompat.h>
#include <util/apptranslator.h>
#include <util/conf/confutil.h>
#include <util/consoleinput.h>
#include <util/fileutil.h>
#include <util/json/jsonutil.h>
#include <util/variantutil.h>

#include "controlobjectutil.h"

using namespace Fort;

namespace {

// The <file-path> argument's index, after the action and its object
inline constexpr int clientFileArgIndex = 2;

// The <file-path> argument of a text read from the standard input
inline constexpr const char *stdinFileArg = "-";

// Of the command's text shown to the user
inline constexpr int shownLineMaxSize = 1000;

// The client's last argument of a JSON result
inline constexpr const char *jsonArg = "--json";

inline constexpr const char *otherDialogText = "Another password dialog is open";

QString clientFileArgPath(const QVariantList &args)
{
    return ControlCommandUtil::clientFilePath(args.value(clientFileArgIndex).toString());
}

bool readClientFile(const QString &filePath, QString &text, ProcessCommandResult &r)
{
    if (!FileUtil::fileExists(filePath)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorNotFound, "File not found: " + filePath);
    }

    // A directory or an unreadable file
    if (!FileUtil::readFile(filePath, text)) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorFailed, "Cannot read the file");
    }

    return true;
}

bool readClientStdin(QString &text, ProcessCommandResult &r)
{
    if (!ConsoleInput::readAll(text)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "No text in the redirected standard input");
    }

    return true;
}

bool writeClientFile(const QString &filePath, const QString &text, bool isBase64Data)
{
    if (isBase64Data) {
        return FileUtil::writeFileData(filePath, QByteArray::fromBase64(text.toLatin1()));
    }

    return FileUtil::writeFile(filePath, text);
}

// The error has the own exit code: CommandResultError
bool isNotFoundResult(const ProcessCommandResult &r)
{
    return r.errorCode == Control::ErrorNotFound;
}

bool parseValue(const QString &text, QVariant &value)
{
    if (value.metaType().id() == QMetaType::QVariantList) {
        return ControlCommandUtil::parseIds(text, value);
    }

    return VariantUtil::parseValue(text, value);
}

QString argKey(const QString &arg)
{
    const int sepIndex = arg.indexOf('=');

    return (sepIndex > 0) ? arg.left(sepIndex) : QString();
}

bool parseFieldArg(const QString &arg, QVariantMap &fields, ProcessCommandResult &r)
{
    const QString key = argKey(arg);
    const auto it = fields.find(key);

    if (key.isEmpty() || it == fields.end()) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorInvalidArgument,
                "Invalid field: " + arg, "Fields: " + fields.keys().join(", "));
    }

    const QString text = arg.mid(key.size() + 1);

    QString idsText = text;
    if (!ControlObjectUtil::convertFieldToIds(key, idsText, r))
        return false;

    if (!parseValue(idsText, it.value())) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, ControlCommandUtil::invalidValueText(key, text));
    }

    return true;
}

bool needsQuotes(const QString &text)
{
    return std::any_of(text.begin(), text.end(), [](QChar c) { return c.isSpace() || c == '"'; });
}

QString quotedText(QString text)
{
    return '"' + text.replace('"', "\"\"") + '"';
}

// A text not quoted is escaped only when isEscaped
QString stringText(const QString &text, bool isEscaped)
{
    if (needsQuotes(text)) {
        return ControlCommandUtil::escapedText(quotedText(text));
    }

    return isEscaped ? ControlCommandUtil::escapedText(text) : text;
}

QString valueText(const QVariant &value, bool isEscaped)
{
    switch (value.metaType().id()) {
    case QMetaType::QVariantList: {
        return ControlCommandUtil::idsText(value);
    }
    default:
        return stringText(VariantUtil::toText(value), isEscaped);
    }
}

QString fieldsText(const QVariantMap &fields, bool isEscaped)
{
    QStringList list;

    for (const auto &[key, value] : QtCompat::keyValueRange(fields)) {
        list.append(key + '=' + valueText(value, isEscaped));
    }

    return list.join(' ');
}

bool isVisibleChar(char32_t c)
{
    constexpr quint32 invisibleCategories = (1u << QChar::Separator_Space)
            | (1u << QChar::Separator_Line) | (1u << QChar::Separator_Paragraph)
            | (1u << QChar::Other_Control) | (1u << QChar::Other_Format)
            | (1u << QChar::Other_Surrogate) | (1u << QChar::Other_PrivateUse)
            | (1u << QChar::Other_NotAssigned);

    return c == ' ' || (invisibleCategories & (1u << QChar::category(c))) == 0;
}

QString charCodeText(char32_t c)
{
    return QString("<U+%1>").arg(uint(c), 4, 16, QChar('0')).toUpper();
}

// The escaped line break breaks the shown line too.
// The long line is broken without a code: the text's layout takes a quadratic time of its length
bool isShownLineEnd(char32_t c, qsizetype lineSize)
{
    return c == '\n' || lineSize >= shownLineMaxSize;
}

QString visibleText(const QString &text)
{
    QString res;
    res.reserve(text.size());

    qsizetype lineStart = 0;

    for (int i = 0; i < text.size(); ++i) {
        const QChar *chars = &text.constData()[i];
        const bool isPair = chars[0].isHighSurrogate() && chars[1].isLowSurrogate();
        const char32_t c = isPair ? QChar::surrogateToUcs4(chars[0], chars[1]) : chars->unicode();

        if (isVisibleChar(c)) {
            res.append(chars, isPair ? 2 : 1);
        } else {
            res.append(charCodeText(c));
        }

        if (isShownLineEnd(c, res.size() - lineStart)) {
            res.append('\n');
            lineStart = res.size();
        }

        i += isPair;
    }

    return res;
}

QString commandArgText(const QString &arg)
{
    const bool isQuoted = arg.isEmpty() || needsQuotes(arg);

    return visibleText(isQuoted ? quotedText(arg) : arg);
}

bool isCommandTooLarge(const QVariantList &args)
{
    qsizetype size = 0;

    for (const QVariant &arg : args) {
        size += arg.toString().size();
    }

    return size > ControlWorker::dataMaxSize;
}

bool checkReadOnlyCommand(ProcessCommandResult &r)
{
    if (!r.isReadOnly) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorReadOnly, "Command line is read-only");
    }

    return true;
}

// The password's dialog of a client's command
struct ClientPasswordDialog
{
    bool isOtherOpen = false;
    Control::ErrorCode rejectedCode = Control::ErrorPasswordRequired;
    const char *rejectedText = nullptr;
    std::function<bool()> ask;
    std::function<void()> close;
};

// The dialog is open only while the client waits for the command's result
bool askClientPassword(const ProcessCommandArgs &p, const ClientPasswordDialog &dialog)
{
    ControlWorker *w = p.worker;

    if (!w->checkConnected() || !w->sendPasswordWait(p.requestId))
        return false;

    // The worker doesn't signal the disconnection while it processes the command
    QObject context;
    QObject::connect(w->socket(), &QLocalSocket::disconnected, &context, dialog.close);
    QTimer::singleShot(ControlWorker::passwordWaitMsecs, &context, dialog.close);

    return dialog.ask() && w->checkConnected();
}

bool checkClientPassword(
        const ProcessCommandArgs &p, ProcessCommandResult &r, const ClientPasswordDialog &dialog)
{
    if (settings()->isService()) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorPasswordRequired,
                "The service cannot ask for the password: run the tray process");
    }

    if (!askClientPassword(p, dialog)) {
        return ControlCommandUtil::setErrorResult(
                r, dialog.rejectedCode, dialog.isOtherOpen ? otherDialogText : dialog.rejectedText);
    }

    settings()->setPasswordTemporaryChecked(true);

    return true;
}

// The connection may be older than the current password
bool isClientPasswordSent(const ControlWorker *w)
{
    return settings()->hasPassword() && w->passwordHash() == settings()->passwordHash();
}

bool checkCommandPassword(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    if (windowManager()->isPasswordUnlocked())
        return true;

    if (isClientPasswordSent(p.worker)) {
        settings()->setPasswordTemporaryChecked(true);
        return true;
    }

    return checkClientPassword(p, r,
            {
                    .isOtherOpen = windowManager()->isPasswordDialogOpen(),
                    .rejectedText = "Password required",
                    .ask = [] { return windowManager()->checkPassword(); },
                    .close = [] { windowManager()->closePasswordDialog(); },
            });
}

bool checkConfirmable(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    if (!settings()->hasPassword()) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorPasswordRequired, "Set the password first");
    }

    // The args are compressed by the client
    if (isCommandTooLarge(p.args)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorTooLarge, "Too large command to confirm");
    }

    return true;
}

bool checkCommandConfirmed(const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    if (r.isReadOnly)
        return true;

    if (!checkConfirmable(p, r))
        return false;

    const QString text = ControlCommandUtil::commandText(p.command, p.args);

    return checkClientPassword(p, r,
            {
                    .isOtherOpen = windowManager()->isCommandDialogOpen(),
                    .rejectedCode = Control::ErrorNotConfirmed,
                    .rejectedText = "Command not confirmed",
                    .ask = [&] { return windowManager()->confirmCommand(text); },
                    .close = [] { windowManager()->closeCommandDialog(); },
            });
}

}

bool ControlCommandUtil::setErrorResult(ProcessCommandResult &r, Control::ErrorCode errorCode,
        const QString &errorMessage, const QString &hint)
{
    r.commandResult = Control::CommandResultError;
    r.errorCode = errorCode;
    r.errorMessage = errorMessage;
    r.hint = hint;

    return false;
}

bool ControlCommandUtil::checkActionResult(
        ProcessCommandResult &r, bool ok, const char *errorMessage)
{
    // The action may have set a more exact error
    if (!ok && r.errorCode == Control::ErrorNone) {
        setErrorResult(r, Control::ErrorFailed,
                r.errorMessage.isEmpty() ? QString(errorMessage) : r.errorMessage);
    }

    return ok;
}

bool ControlCommandUtil::isErrorResult(const ProcessCommandResult &r, bool ok)
{
    return !ok || r.commandResult == Control::CommandResultError;
}

QVariantList ControlCommandUtil::resultToVariants(const ProcessCommandResult &r)
{
    return { r.commandResult, r.errorMessage, r.errorCode, r.hint, r.warnings };
}

void ControlCommandUtil::resultFromVariants(ProcessCommandResult &r, const QVariantList &args)
{
    // An older instance sends only the first two
    if (args.size() < 2)
        return;

    r.commandResult = args[0].value<Control::CommandResult>();
    r.errorMessage = args[1].toString();
    r.errorCode = args.value(2).value<Control::ErrorCode>();
    r.hint = args.value(3).toString();
    r.warnings += args.value(4).toStringList(); // after the client's own ones
}

bool ControlCommandUtil::setTextErrorResult(ProcessCommandResult &r, bool ok)
{
    if (!r.hint.isEmpty()) {
        r.errorMessage += '\n' + r.hint;
    }

    return ok || isNotFoundResult(r);
}

bool ControlCommandUtil::setJsonErrorResult(ProcessCommandResult &r)
{
    const QVariantMap fields = {
        { "ok", false },
        { "code", Control::errorCodeName(r.errorCode) },
        { "error", r.errorMessage },
        { "hint", r.hint },
    };

    r.errorMessage = JsonUtil::variantToJsonText(fields);

    return isNotFoundResult(r);
}

void ControlCommandUtil::setJsonOkResult(ProcessCommandResult &r)
{
    r.commandResult = Control::CommandResultNone;

    // The running instance has made the JSON
    if (!r.errorMessage.isEmpty())
        return;

    QVariantMap fields = { { "ok", true } };

    if (!r.warnings.isEmpty()) {
        fields.insert("warnings", r.warnings);
    }

    r.errorMessage = JsonUtil::variantToJsonText(fields);
}

void ControlCommandUtil::appendJsonArg(QVariantList &args)
{
    args.append(QString(jsonArg));
}

bool ControlCommandUtil::takeJsonArg(QVariantList &args)
{
    if (args.isEmpty() || args.last().toString() != jsonArg)
        return false;

    args.removeLast();

    return true;
}

bool ControlCommandUtil::setTextResult(
        ProcessCommandResult &r, const QString &text, const QVariantMap &fields)
{
    r.errorMessage = r.isJson ? JsonUtil::variantToJsonText(fields) : text;

    return true;
}

bool ControlCommandUtil::setObjectResult(ProcessCommandResult &r, const QVariantMap &fields)
{
    r.errorMessage = r.isJson ? JsonUtil::variantToJsonText(fields) : fieldsToText(fields);

    return true;
}

bool ControlCommandUtil::setReportResult(ProcessCommandResult &r, int stateIndex,
        const QString &stateName, const QVariantMap &details)
{
    r.commandResult = Control::CommandResult(Control::CommandResultBase + stateIndex);

    QVariantMap fields = details;
    fields.insert("value", stateName);

    return setTextResult(r, stateName, fields);
}

bool ControlCommandUtil::setIdResult(ProcessCommandResult &r, qint64 id)
{
    return setTextResult(r, QString::number(id), { { "ok", true }, { "id", id } });
}

bool ControlCommandUtil::setListResult(
        ProcessCommandResult &r, bool ok, const QVariantList &objects)
{
    if (!ok) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorFailed, "Cannot read the list");
    }

    if (r.isJson) {
        r.errorMessage = JsonUtil::variantToJsonText(objects);
        return true;
    }

    QStringList lines;

    for (const QVariant &object : objects) {
        lines.append(fieldsToText(object.toMap()));
    }

    r.errorMessage = lines.join('\n');

    return true;
}

bool ControlCommandUtil::checkCommandActionPassword(
        const ProcessCommandArgs &p, ProcessCommandResult &r)
{
    switch (r.cmdLineMode) {
    case Control::CmdLineFull: {
        return checkCommandPassword(p, r);
    }
    case Control::CmdLineConfirmed: {
        return checkCommandConfirmed(p, r);
    }
    case Control::CmdLineReadOnly: {
        return checkReadOnlyCommand(r);
    }
    default:
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorDisabled, "Command line disabled");
    }
}

void ControlCommandUtil::uncheckCommandActionPassword()
{
    settings()->setPasswordTemporaryChecked(false);
}

bool ControlCommandUtil::parseFieldArgs(
        const QVariantList &args, int index, QVariantMap &fields, ProcessCommandResult &r)
{
    for (int i = index; i < args.size(); ++i) {
        if (!parseFieldArg(args[i].toString(), fields, r))
            return false;
    }

    return true;
}

bool ControlCommandUtil::isFieldArg(const QString &arg, const QVariantMap &fields)
{
    const QString key = argKey(arg);

    return !key.isEmpty() && fields.contains(key);
}

QString ControlCommandUtil::invalidValueText(const QString &key, const QString &text)
{
    return "Invalid value: " + key + '=' + text;
}

int ControlCommandUtil::nameIndex(const QVariantMap &fields, const QString &key,
        const QStringList &names, ProcessCommandResult &r)
{
    const QString text = fields[key].toString();
    const int index = names.indexOf(text);

    if (index < 0) {
        setErrorResult(r, Control::ErrorInvalidArgument, invalidValueText(key, text),
                "Values: " + names.join(", "));
    }

    return index;
}

bool ControlCommandUtil::parseIds(const QString &text, QVariant &ids)
{
    QVariantList list;

    for (const auto &idText : text.split(',', Qt::SkipEmptyParts)) {
        const int id = idText.toInt();
        if (id < 1 || id > 32)
            return false;

        list.append(id);
    }

    ids = list;

    return true;
}

QString ControlCommandUtil::idsText(const QVariant &ids)
{
    return ids.toStringList().join(',');
}

QVariant ControlCommandUtil::maskIds(quint32 mask)
{
    QVariantList ids;

    for (int id = 1; mask != 0; ++id, mask >>= 1) {
        if ((mask & 1) != 0) {
            ids.append(id);
        }
    }

    return ids;
}

quint32 ControlCommandUtil::idsMask(const QVariant &ids)
{
    quint32 mask = 0;

    for (const QVariant &id : ids.toList()) {
        mask |= quint32(1) << (id.toInt() - 1);
    }

    return mask;
}

QString ControlCommandUtil::escapedText(QString text)
{
    return text.replace('\\', "\\\\")
            .replace('\r', "\\r")
            .replace('\n', "\\n")
            .replace('\t', "\\t");
}

QString ControlCommandUtil::fieldsToText(const QVariantMap &fields)
{
    return fieldsText(fields, /*isEscaped=*/false);
}

QString ControlCommandUtil::escapedFieldsToText(const QVariantMap &fields)
{
    return fieldsText(fields, /*isEscaped=*/true);
}

QString ControlCommandUtil::commandText(Control::Command command, const QVariantList &args)
{
    // The mark keeps the order of the right-to-left arguments
    static const QString separator = QString(QChar(0x200E)) + ' ';

    QString text = Control::commandName(command);

    for (const QVariant &arg : args) {
        text += separator + commandArgText(arg.toString());
    }

    return text;
}

QString ControlCommandUtil::clientFilePath(const QString &path)
{
    // The working directory is changed to the program's one on startup
    const QDir currentDir(settings()->initialCurrentPath());

    return currentDir.absoluteFilePath(path);
}

void ControlCommandUtil::convertClientAppPathArg(QVariantList &args, int index)
{
    if (index < args.size()) {
        args[index] = FileUtil::networkPath(args[index].toString().trimmed());
    }
}

bool ControlCommandUtil::readClientFileArg(QVariantList &args, ProcessCommandResult &r)
{
    const bool isStdin = (args.value(clientFileArgIndex).toString() == stdinFileArg);

    QString text;
    if (!(isStdin ? readClientStdin(text, r) : readClientFile(clientFileArgPath(args), text, r)))
        return false;

    // The texts' lines are split by '\n'
    args[clientFileArgIndex] = text.replace("\r\n", "\n");

    return true;
}

bool ControlCommandUtil::writeClientFileArg(
        const QVariantList &args, ProcessCommandResult &r, bool isBase64Data)
{
    if (!writeClientFile(clientFileArgPath(args), r.errorMessage, isBase64Data)) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorFailed, "Cannot write the file");
    }

    r.errorMessage.clear();

    return true;
}

QVariantMap ControlCommandUtil::reasonFields(int reason, quint16 ruleId, quint8 zoneId)
{
    const AppTranslator::SourceTextScope sourceTextScope;

    return {
        { "reason", reason },
        { "reasonText", ConnListModel::reasonText(FortConnReason(reason)) },
        { "rule", int(ruleId) },
        { "ruleName", confRuleManager()->ruleNameById(ruleId) },
        { "zone", int(zoneId) },
        { "zoneName", confZoneManager()->zoneNameById(zoneId) },
    };
}

bool ControlCommandUtil::findRuleByName(
        const QString &ruleName, Rule &rule, ProcessCommandResult &r)
{
    const auto ruleList = confRuleManager()->getRulesByName(ruleName);

    if (ruleList.isEmpty()) {
        return setErrorResult(
                r, Control::ErrorNotFound, "Rule not found: " + ruleName, "List them: rule list");
    }

    if (ruleList.size() > 1) {
        return setErrorResult(r, Control::ErrorAmbiguous, "Rule name is ambiguous: " + ruleName,
                "Rename the rules of the same name in the Rules window");
    }

    rule = ruleList.first();

    return true;
}

bool ControlCommandUtil::findRuleIdByName(
        const QString &ruleName, quint16 &ruleId, ProcessCommandResult &r)
{
    Rule rule;

    if (!ruleName.isEmpty() && !findRuleByName(ruleName, rule, r))
        return false;

    ruleId = rule.ruleId;

    return true;
}

bool ControlCommandUtil::proxyExists(uint proxyId)
{
    if (proxyId == 0 || proxyId > uint(ConfUtil::proxyMaxCount()))
        return false;

    return !confProxyManager()->proxyNameById(proxyId).isEmpty();
}

QStringList ControlCommandUtil::blockTrafficNames()
{
    return { "no", "inet", "lan", "inet-lan", "all" };
}

QStringList ControlCommandUtil::filterModeNames()
{
    return { "learn", "ask", "block", "allow", "ignore" };
}
