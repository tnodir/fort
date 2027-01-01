#pragma once

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <googletest.h>

#include <control/command/controlcommandmanager.h>
#include <control/command/controlhelputil.h>
#include <control/command/controlruletextutil.h>
#include <control/control.h>
#include <util/fileutil.h>

class ControlHelpUtilTest : public Test
{
protected:
    static QJsonDocument json(const QStringList &args);

    // The agents' guide, as it's installed
    static QString agentsText();

    // The lines of the Markdown's code blocks of the language, by blocks
    static QStringList codeBlocks(const QString &text, const QString &language);
};

QString ControlHelpUtilTest::agentsText()
{
    QString text;
    EXPECT_TRUE(FileUtil::readFile(":/data/AGENTS.md", text));

    return text.replace("\r\n", "\n");
}

QStringList ControlHelpUtilTest::codeBlocks(const QString &text, const QString &language)
{
    const QStringList parts = ('\n' + text).split("\n```");

    QStringList blocks;

    // The odd parts are inside of the blocks
    for (int i = 1; i < parts.size(); i += 2) {
        const QString &part = parts.at(i);
        const int pos = part.indexOf('\n');

        if (language.isNull() || part.left(pos) == language) {
            blocks.append(part.mid(pos + 1));
        }
    }

    return blocks;
}

QJsonDocument ControlHelpUtilTest::json(const QStringList &args)
{
    ProcessCommandResult r;
    r.isJson = true;

    EXPECT_TRUE(ControlHelpUtil::processCommand(args, r)) << r.errorMessage.toStdString();

    return QJsonDocument::fromJson(r.errorMessage.toUtf8());
}

TEST_F(ControlHelpUtilTest, commandHelps)
{
    for (int i = Control::CommandMain; i <= Control::CommandReport; ++i) {
        const auto command = Control::Command(i);
        const QString name = Control::commandName(command);

        const ControlCommandHelp help = ControlCommandManager::commandHelp(command);

        ASSERT_FALSE(QString(help.summary).isEmpty()) << name.toStdString();
        ASSERT_FALSE(help.usages.isEmpty()) << name.toStdString();

        for (const QString &usage : help.usages) {
            ASSERT_TRUE(usage.startsWith(name + ' ')) << usage.toStdString();
        }
    }
}

TEST_F(ControlHelpUtilTest, usageText)
{
    ControlCommandHelp help = { .usages = { "a b", "a c <d>" } };
    ASSERT_EQ(help.usageText(), "Usage: a b\n       a c <d>");

    help.notes = QStringList { "<d>: e" };
    ASSERT_EQ(help.usageText(), "Usage: a b\n       a c <d>\n<d>: e");
}

TEST_F(ControlHelpUtilTest, commands)
{
    ProcessCommandResult r;
    ASSERT_TRUE(ControlHelpUtil::processCommand({}, r));
    ASSERT_EQ(r.errorCode, Control::ErrorNone);
    ASSERT_TRUE(r.errorMessage.contains("\n  prog            Manage the programs"));
    ASSERT_TRUE(r.errorMessage.contains("\n  help agent      "));

    ProcessCommandResult helpResult;
    ASSERT_TRUE(ControlHelpUtil::processCommand({ "help" }, helpResult));
    ASSERT_EQ(helpResult.errorMessage, r.errorMessage);

    const QJsonArray rows = json({}).array();
    ASSERT_EQ(rows.first().toObject()["command"].toString(), "home");
    ASSERT_FALSE(rows.first().toObject()["summary"].toString().isEmpty());
}

TEST_F(ControlHelpUtilTest, command)
{
    ProcessCommandResult r;
    ASSERT_TRUE(ControlHelpUtil::processCommand({ "history" }, r));
    ASSERT_EQ(r.errorMessage,
            "Clear the Connections History\n"
            "Usage: history clear <app-path>|all");

    const QJsonObject object = json({ "history" }).object();
    ASSERT_EQ(object["command"].toString(), "history");
    ASSERT_EQ(object["usages"].toArray(), QJsonArray { "history clear <app-path>|all" });
    ASSERT_TRUE(object["notes"].isArray());
}

TEST_F(ControlHelpUtilTest, unknownCommand)
{
    ProcessCommandResult r;
    ASSERT_FALSE(ControlHelpUtil::processCommand({ "bad" }, r));
    ASSERT_EQ(r.errorCode, Control::ErrorUnknownCommand);
    ASSERT_EQ(r.errorMessage, "Unknown control command: bad");
    ASSERT_TRUE(r.hint.startsWith("Commands: home, graph, ")) << r.hint.toStdString();

    ASSERT_FALSE(ControlHelpUtil::setUnknownCommandResult(r, "--json"));
    ASSERT_EQ(r.hint, "Place the options after the command");
}

TEST_F(ControlHelpUtilTest, sectionText)
{
    const QString text = "# Title\n## A\na\n### Sub\nb\n\n## A B\nc";

    ASSERT_EQ(ControlHelpUtil::sectionText(text, "A"), "## A\na\n### Sub\nb");
    ASSERT_EQ(ControlHelpUtil::sectionText(text, "A B"), "## A B\nc");
    ASSERT_TRUE(ControlHelpUtil::sectionText(text, "Sub").isEmpty());
}

TEST_F(ControlHelpUtilTest, agentsSections)
{
    const QString text = agentsText();

    ASSERT_FALSE(ControlHelpUtil::sectionText(text, "Rule texts").isEmpty());
    ASSERT_FALSE(ControlHelpUtil::sectionText(text, "How Fort decides").isEmpty());

    // A "## " line ends a section, even inside of a code block
    for (const QString &block : codeBlocks(text, {})) {
        ASSERT_FALSE(('\n' + block).contains("\n## ")) << block.toStdString();
    }
}

TEST_F(ControlHelpUtilTest, agentsRuleTexts)
{
    const QStringList blocks = codeBlocks(agentsText(), "text");
    ASSERT_FALSE(blocks.isEmpty());

    for (const QString &block : blocks) {
        ProcessCommandResult r;
        ASSERT_TRUE(ControlRuleTextUtil::validateRuleText(r, block))
                << block.toStdString() << r.errorMessage.toStdString();
    }
}

TEST_F(ControlHelpUtilTest, agentsCommands)
{
    static const QString prefix("FortCtl ");

    int count = 0;

    for (const QString &block : codeBlocks(agentsText(), {})) {
        for (const QString &line : block.split('\n')) {
            const QString name = line.mid(prefix.size()).section(' ', 0, 0);

            if (!line.startsWith(prefix) || name.startsWith('<'))
                continue;

            ASSERT_NE(Control::commandByName(name), Control::CommandNone) << line.toStdString();
            ++count;
        }
    }

    ASSERT_GT(count, 0);
}
