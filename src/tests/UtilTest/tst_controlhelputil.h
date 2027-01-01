#pragma once

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <googletest.h>

#include <control/command/controlcommandmanager.h>
#include <control/command/controlhelputil.h>
#include <control/control.h>

class ControlHelpUtilTest : public Test
{
protected:
    static QJsonDocument json(const QStringList &args);
};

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
