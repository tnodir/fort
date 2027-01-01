#include "controlhelputil.h"

#include <control/control.h>
#include <util/fileutil.h>

#include "controlcommandhelp.h"
#include "controlcommandmanager.h"
#include "controlcommandutil.h"

namespace {

// The guide's text or its section
struct HelpTopic
{
    const char *name;
    const char *heading; // null - the whole text
    const char *summary;
};

inline constexpr HelpTopic helpTopics[] = {
    { .name = "agent", .heading = nullptr, .summary = "The guide for AI agents" },
    { .name = "rules", .heading = "Rule texts", .summary = "The guide's syntax of the Rules" },
    { .name = "decide",
            .heading = "How Fort decides",
            .summary = "The guide's order of the checks of a connection" },
};

const HelpTopic *helpTopicByName(const QString &name)
{
    for (const auto &topic : helpTopics) {
        if (name == QLatin1String(topic.name))
            return &topic;
    }

    return nullptr;
}

QVariantMap commandRow(const QString &command, const char *summary)
{
    return { { "command", command }, { "summary", summary } };
}

QVariantList commandRows()
{
    QVariantList rows;

    for (int i = Control::CommandMain; i <= Control::CommandReport; ++i) {
        const auto command = Control::Command(i);

        rows.append(commandRow(Control::commandName(command),
                ControlCommandManager::commandHelp(command).summary));
    }

    rows.append(commandRow("help <command>", "The command's usage"));

    for (const auto &topic : helpTopics) {
        rows.append(commandRow(QString("help ") + topic.name, topic.summary));
    }

    return rows;
}

QString commandsText(const QVariantList &rows)
{
    QString text = "Usage: FortCtl <command> [<argument>...] [<option>...]\n"
                   "       FortFirewall.exe -c <command> [<argument>...] [<option>...]\n"
                   "\n"
                   "Commands:\n";

    for (const QVariant &row : rows) {
        const QVariantMap fields = row.toMap();

        text += "  " + fields["command"].toString().leftJustified(16) + fields["summary"].toString()
                + '\n';
    }

    return text
            + "\n"
              "Options:\n"
              "  --json            Write the output as JSON, the error too\n"
              "  -o <file>         Write the output to the file\n"
              "  --password-stdin  Read the password from the first line of the standard input";
}

bool setCommandsResult(ProcessCommandResult &r)
{
    const QVariantList rows = commandRows();

    if (r.isJson) {
        return ControlCommandUtil::setListResult(r, /*ok=*/true, rows);
    }

    r.errorMessage = commandsText(rows);

    return true;
}

bool setCommandResult(ProcessCommandResult &r, Control::Command command)
{
    const ControlCommandHelp help = ControlCommandManager::commandHelp(command);

    QVariantMap fields = commandRow(Control::commandName(command), help.summary);
    fields.insert("usages", help.usages);
    fields.insert("notes", help.notes);

    return ControlCommandUtil::setTextResult(
            r, QLatin1String(help.summary) + '\n' + help.usageText(), fields);
}

bool setTopicResult(ProcessCommandResult &r, const HelpTopic &topic)
{
    const QString filePath = FileUtil::appBinLocation() + "/AGENTS.md";

    QString text;
    if (!FileUtil::readFile(filePath, text)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorFailed, "Cannot read the file: " + filePath);
    }

    text.replace("\r\n", "\n");

    if (topic.heading) {
        text = ControlHelpUtil::sectionText(text, topic.heading);
    }

    return ControlCommandUtil::setTextResult(r, text.trimmed(), { { "text", text } });
}

QString commandNamesText()
{
    QStringList names;

    for (int i = Control::CommandMain; i <= Control::CommandReport; ++i) {
        names.append(Control::commandName(Control::Command(i)));
    }

    return names.join(", ");
}

}

bool ControlHelpUtil::processCommand(const QStringList &args, ProcessCommandResult &r)
{
    if (args.isEmpty() || args.first() == Control::helpCommandName) {
        return setCommandsResult(r);
    }

    const QString &name = args.first();

    if (const HelpTopic *topic = helpTopicByName(name)) {
        return setTopicResult(r, *topic);
    }

    const Control::Command command = Control::commandByName(name);

    if (command == Control::CommandNone) {
        return setUnknownCommandResult(r, name);
    }

    return setCommandResult(r, command);
}

bool ControlHelpUtil::setUnknownCommandResult(
        ProcessCommandResult &r, const QString &controlCommand)
{
    // The option's value is the next argument, whatever it is
    const QString hint = controlCommand.startsWith('-') ? "Place the options after the command"
                                                        : "Commands: " + commandNamesText();

    return ControlCommandUtil::setErrorResult(
            r, Control::ErrorUnknownCommand, "Unknown control command: " + controlCommand, hint);
}

QString ControlHelpUtil::sectionText(const QString &text, const QString &heading)
{
    static const QString prefix("\n## ");

    const QString lines = '\n' + text + '\n';

    const qsizetype start = lines.indexOf(prefix + heading + '\n');
    if (start < 0)
        return {};

    const qsizetype end = lines.indexOf(prefix, start + prefix.size());

    return lines.mid(start, (end < 0) ? -1 : end - start).trimmed();
}
