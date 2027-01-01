#pragma once

#include <QRect>

#include <googletest.h>

#include <control/command/controlcommandutil.h>

class ControlCommandUtilTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    QVariantMap fields() const;
};

void ControlCommandUtilTest::SetUp() { }

void ControlCommandUtilTest::TearDown() { }

QVariantMap ControlCommandUtilTest::fields() const
{
    return { { "flag", false }, { "seconds", QVariant::fromValue(quint16(30)) }, { "count", 5 },
        { "id", QVariant::fromValue(quint8(7)) }, { "name", "A" }, { "ids", QVariantList { 2 } } };
}

TEST_F(ControlCommandUtilTest, parseFieldArgs)
{
    QVariantMap map = fields();
    ProcessCommandResult r;

    ASSERT_TRUE(ControlCommandUtil::parseFieldArgs(
            { "set", "flag=1", "seconds=65535", "count=-2", "id=255", "name=B C=D", "ids=1,32" }, 1,
            map, r));

    ASSERT_EQ(map["flag"], QVariant(true));
    ASSERT_EQ(map["seconds"], QVariant::fromValue(quint16(65535)));
    ASSERT_EQ(map["count"], QVariant(-2));
    ASSERT_EQ(map["id"], QVariant::fromValue(quint8(255)));
    ASSERT_EQ(map["name"], QVariant("B C=D"));
    ASSERT_EQ(map["ids"], QVariant(QVariantList { 1, 32 }));
    ASSERT_EQ(ControlCommandUtil::idsMask(map["ids"]), 0x80000001);

    ASSERT_TRUE(ControlCommandUtil::parseFieldArgs({ "flag=false" }, 0, map, r));
    ASSERT_EQ(map["flag"], QVariant(false));

    ASSERT_TRUE(ControlCommandUtil::parseFieldArgs({ "name=", "ids=" }, 0, map, r));
    ASSERT_EQ(map["name"], QVariant(QString()));
    ASSERT_EQ(map["ids"], QVariant(QVariantList {}));
}

TEST_F(ControlCommandUtilTest, parseFieldArgsBad)
{
    const QStringList badArgs = { "flag", "=1", "unknown=1", "flag=2", "flag=yes", "seconds=65536",
        "seconds=-1", "count=1.5", "count=", "id=256", "ids=0", "ids=33", "ids=1,x" };

    for (const QString &arg : badArgs) {
        QVariantMap map = fields();
        ProcessCommandResult r;

        ASSERT_FALSE(ControlCommandUtil::parseFieldArgs({ arg }, 0, map, r)) << arg.toStdString();
        ASSERT_TRUE(r.errorMessage.endsWith(": " + arg)) << r.errorMessage.toStdString();
        ASSERT_EQ(r.errorCode, Control::ErrorInvalidArgument);
        ASSERT_EQ(map, fields()) << arg.toStdString();
    }
}

TEST_F(ControlCommandUtilTest, isFieldArg)
{
    ASSERT_TRUE(ControlCommandUtil::isFieldArg("count=1", fields()));
    ASSERT_TRUE(ControlCommandUtil::isFieldArg("name=", fields()));

    ASSERT_FALSE(ControlCommandUtil::isFieldArg("count", fields()));
    ASSERT_FALSE(ControlCommandUtil::isFieldArg("=1", fields()));
    ASSERT_FALSE(ControlCommandUtil::isFieldArg("C:\\a=b\\c.exe", fields()));
}

TEST_F(ControlCommandUtilTest, nameIndex)
{
    const QStringList names = { "A", "B" };
    ProcessCommandResult r;

    ASSERT_EQ(ControlCommandUtil::nameIndex(fields(), "name", names, r), 0);
    ASSERT_TRUE(r.errorMessage.isEmpty());

    ASSERT_EQ(ControlCommandUtil::nameIndex({ { "name", "C" } }, "name", names, r), -1);
    ASSERT_EQ(r.errorMessage, "Invalid value: name=C");
    ASSERT_EQ(r.errorCode, Control::ErrorInvalidArgument);
    ASSERT_EQ(r.hint, "Values: A, B");
}

TEST_F(ControlCommandUtilTest, checkActionResult)
{
    ProcessCommandResult r;

    ASSERT_TRUE(ControlCommandUtil::checkActionResult(r, /*ok=*/true, "Cannot save"));
    ASSERT_FALSE(ControlCommandUtil::isErrorResult(r, /*ok=*/true));
    ASSERT_TRUE(r.errorMessage.isEmpty());

    ASSERT_FALSE(ControlCommandUtil::checkActionResult(r, /*ok=*/false, "Cannot save"));
    ASSERT_EQ(r.errorCode, Control::ErrorFailed);
    ASSERT_EQ(r.errorMessage, "Cannot save");

    // The action's own error is kept
    r = {};
    r.errorMessage = "No tooltip";

    ASSERT_FALSE(ControlCommandUtil::checkActionResult(r, /*ok=*/false, "Cannot save"));
    ASSERT_EQ(r.errorCode, Control::ErrorFailed);
    ASSERT_EQ(r.errorMessage, "No tooltip");

    ControlCommandUtil::setErrorResult(r, Control::ErrorNotFound, "Rule not found", "List them");

    ASSERT_FALSE(ControlCommandUtil::checkActionResult(r, /*ok=*/false, "Cannot save"));
    ASSERT_EQ(r.errorCode, Control::ErrorNotFound);
    ASSERT_EQ(r.errorMessage, "Rule not found");
}

TEST_F(ControlCommandUtilTest, resultVariants)
{
    ProcessCommandResult r;
    ControlCommandUtil::setErrorResult(r, Control::ErrorNotFound, "Rule not found", "List them");

    ProcessCommandResult sent;
    ControlCommandUtil::resultFromVariants(sent, ControlCommandUtil::resultToVariants(r));

    ASSERT_EQ(sent.commandResult, Control::CommandResultError);
    ASSERT_EQ(sent.errorCode, Control::ErrorNotFound);
    ASSERT_EQ(sent.errorMessage, "Rule not found");
    ASSERT_EQ(sent.hint, "List them");
    ASSERT_TRUE(sent.warnings.isEmpty());

    ASSERT_TRUE(ControlCommandUtil::setJsonErrorResult(sent));
    ASSERT_EQ(sent.errorMessage,
            R"({"code":"not_found","error":"Rule not found","hint":"List them","ok":false})");
}

TEST_F(ControlCommandUtilTest, errorResultExitCode)
{
    const struct
    {
        Control::ErrorCode errorCode;
        bool isNotFound;
    } tests[] = {
        { Control::ErrorNotFound, true },
        { Control::ErrorAmbiguous, false },
        { Control::ErrorFailed, false },
    };

    for (const auto &test : tests) {
        ProcessCommandResult r;
        ControlCommandUtil::setErrorResult(r, test.errorCode, "Error", "Hint");

        ProcessCommandResult jsonResult = r;

        // The same with the JSON and without it
        ASSERT_EQ(ControlCommandUtil::setTextErrorResult(r, /*ok=*/false), test.isNotFound);
        ASSERT_EQ(ControlCommandUtil::setJsonErrorResult(jsonResult), test.isNotFound);

        ASSERT_EQ(r.commandResult, Control::CommandResultError);
        ASSERT_EQ(r.errorMessage, "Error\nHint");
    }

    // The command's own exit code, e.g. of "dns test"
    ProcessCommandResult r;
    ControlCommandUtil::setErrorResult(r, Control::ErrorFailed, "Error");

    ASSERT_TRUE(ControlCommandUtil::setTextErrorResult(r, /*ok=*/true));
    ASSERT_EQ(r.errorMessage, "Error");
}

TEST_F(ControlCommandUtilTest, jsonOkResult)
{
    ProcessCommandResult r;
    r.warnings = { "B" };

    // The client's own warnings are kept
    ProcessCommandResult sent;
    sent.warnings = { "A" };
    ControlCommandUtil::resultFromVariants(sent, ControlCommandUtil::resultToVariants(r));
    ASSERT_EQ(sent.warnings, QStringList({ "A", "B" }));

    ControlCommandUtil::setJsonOkResult(sent);
    ASSERT_EQ(sent.errorMessage, R"({"ok":true,"warnings":["A","B"]})");

    r = {};
    ControlCommandUtil::setJsonOkResult(r);
    ASSERT_EQ(r.errorMessage, R"({"ok":true})");

    // The report's JSON as is, its exit code is of the success
    r = {};
    r.isJson = true;
    ASSERT_TRUE(ControlCommandUtil::setReportResult(r, 1, "off", { { "error", "E" } }));
    ASSERT_EQ(int(r.commandResult), 71);

    ControlCommandUtil::setJsonOkResult(r);
    ASSERT_EQ(r.errorMessage, R"({"error":"E","value":"off"})");
    ASSERT_EQ(r.commandResult, Control::CommandResultNone);
}

TEST_F(ControlCommandUtilTest, resultVariantsOfOlderInstance)
{
    ProcessCommandResult r;
    ControlCommandUtil::resultFromVariants(r, { Control::CommandResultNone, "Invalid command" });

    ASSERT_EQ(r.errorCode, Control::ErrorNone);

    ASSERT_FALSE(ControlCommandUtil::setJsonErrorResult(r));
    ASSERT_EQ(
            r.errorMessage, R"({"code":"failed","error":"Invalid command","hint":"","ok":false})");
}

TEST_F(ControlCommandUtilTest, errorCodeName)
{
    ASSERT_STREQ(Control::errorCodeName(Control::ErrorFailed), "failed");
    ASSERT_STREQ(Control::errorCodeName(Control::ErrorTooLarge), "too_large");

    // Of a newer instance
    ASSERT_STREQ(Control::errorCodeName(Control::ErrorCode(100)), "failed");
    ASSERT_STREQ(Control::errorCodeName(Control::ErrorCode(-1)), "failed");
}

TEST_F(ControlCommandUtilTest, maskIds)
{
    ASSERT_EQ(ControlCommandUtil::maskIds(0), QVariant(QVariantList {}));
    ASSERT_EQ(ControlCommandUtil::maskIds(0x80000005), QVariant(QVariantList { 1, 3, 32 }));
    ASSERT_EQ(ControlCommandUtil::idsMask(QVariantList { 1, 3, 32 }), 0x80000005);
}

TEST_F(ControlCommandUtilTest, escapedText)
{
    ASSERT_EQ(ControlCommandUtil::escapedText("a\\n\r\n\tb"), "a\\\\n\\r\\n\\tb");
    ASSERT_EQ(ControlCommandUtil::escapedText("a b"), "a b");
}

TEST_F(ControlCommandUtilTest, commandText)
{
    const auto commandText = [](const QVariantList &args) {
        return ControlCommandUtil::commandText(Control::CommandProg, args);
    };

    const QString prog = QString("prog") + QChar(0x200E) + ' ';

    ASSERT_EQ(commandText({}), "prog");
    ASSERT_EQ(commandText({ "allow", "C:\\a.exe" }), prog + "allow" + QChar(0x200E) + " C:\\a.exe");
    ASSERT_EQ(commandText({ "C:\\a b\\c.exe" }), prog + "\"C:\\a b\\c.exe\"");
    ASSERT_EQ(commandText({ "a\"b" }), prog + "\"a\"\"b\"");
    ASSERT_EQ(commandText({ "" }), prog + "\"\"");

    // The line breaks are shown with their codes
    ASSERT_EQ(commandText({ "a\r\nb" }), prog + "\"a<U+000D><U+000A>\nb\"");
    ASSERT_EQ(commandText({ QString(QChar(0x2028)) }), prog + "\"<U+2028>\"");

    // The long lines are broken without a code
    ASSERT_EQ(commandText({ QString(1500, 'a') }),
            prog + QString(1000, 'a') + '\n' + QString(500, 'a'));

    // The invisible characters and the direction overrides
    ASSERT_EQ(commandText({ QString("exe.") + QChar(0x202E) + "a" }), prog + "exe.<U+202E>a");
    ASSERT_EQ(commandText({ QString("a") + QChar(0x200B) }), prog + "a<U+200B>");
    ASSERT_EQ(commandText({ QString("a") + QChar(0xA0) }), prog + "\"a<U+00A0>\"");
    ASSERT_EQ(commandText({ QString("a") + QChar(0) }), prog + "a<U+0000>");

    // Surrogates: a tag, a visible character and a lone one
    ASSERT_EQ(commandText({ QString::fromUtf8("\xF3\xA0\x81\x81") }), prog + "<U+E0041>");
    ASSERT_EQ(commandText({ QString::fromUtf8("\xF0\x9F\x98\x80") }),
            prog + QString::fromUtf8("\xF0\x9F\x98\x80"));
    ASSERT_EQ(commandText({ QString(QChar(0xD800)) }), prog + "<U+D800>");
}

TEST_F(ControlCommandUtilTest, fieldsToText)
{
    ASSERT_EQ(ControlCommandUtil::fieldsToText(fields()),
            "count=5 flag=0 id=7 ids=2 name=A seconds=30");
    ASSERT_EQ(ControlCommandUtil::fieldsToText({ { "flag", true } }), "flag=1");
    ASSERT_EQ(ControlCommandUtil::fieldsToText({ { "ids", QVariantList { 1, 3 } } }), "ids=1,3");
    ASSERT_EQ(
            ControlCommandUtil::fieldsToText({ { "a", "B C" }, { "b", "D\"E" }, { "c", "F\nG" } }),
            "a=\"B C\" b=\"D\"\"E\" c=\"F\\nG\"");
    ASSERT_EQ(ControlCommandUtil::fieldsToText(
                      { { "a", "C:\\A B\\n.exe" }, { "b", "C:\\A\\n.exe" } }),
            "a=\"C:\\\\A B\\\\n.exe\" b=C:\\A\\n.exe");
    ASSERT_EQ(ControlCommandUtil::fieldsToText({ { "r", QRect(1, 2, 3, 4) } }), "r=\"1,2 3x4\"");
    ASSERT_EQ(ControlCommandUtil::fieldsToText({}), QString());
}

TEST_F(ControlCommandUtilTest, jsonArg)
{
    QVariantList args = { "list" };
    ASSERT_FALSE(ControlCommandUtil::takeJsonArg(args));

    ControlCommandUtil::appendJsonArg(args);
    ASSERT_EQ(args.size(), 2);

    ASSERT_TRUE(ControlCommandUtil::takeJsonArg(args));
    ASSERT_EQ(args, QVariantList { "list" });
}

TEST_F(ControlCommandUtilTest, jsonResult)
{
    ProcessCommandResult r;
    r.isJson = true;

    // The 1-byte integers are numbers, the non-ASCII characters are escaped
    const QVariantMap map = { { "flag", true }, { "id", QVariant::fromValue(quint8(7)) },
        { "ids", QVariantList { QVariant::fromValue(quint8(1)), 3 } },
        { "name", QString::fromUtf8("\xc3\xa9 \"\n\xf0\x9f\x98\x80") } };
    const QString json = "{\"flag\":true,\"id\":7,\"ids\":[1,3],"
                         "\"name\":\"\\u00e9 \\\"\\n\\ud83d\\ude00\"}";

    ASSERT_TRUE(ControlCommandUtil::setObjectResult(r, map));
    ASSERT_EQ(r.errorMessage, json);

    ASSERT_TRUE(ControlCommandUtil::setListResult(r, /*ok=*/true, { map, map }));
    ASSERT_EQ(r.errorMessage, '[' + json + ',' + json + ']');

    ASSERT_TRUE(ControlCommandUtil::setListResult(r, /*ok=*/true, {}));
    ASSERT_EQ(r.errorMessage, "[]");

    ASSERT_FALSE(ControlCommandUtil::setListResult(r, /*ok=*/false, {}));
    ASSERT_EQ(r.errorMessage, "Cannot read the list");
}

TEST_F(ControlCommandUtilTest, escapedFieldsToText)
{
    ASSERT_EQ(ControlCommandUtil::escapedFieldsToText(
                      { { "a", "C:\\A B\\n.exe" }, { "b", "C:\\A\\n.exe" }, { "c", "D\"E" } }),
            "a=\"C:\\\\A B\\\\n.exe\" b=C:\\\\A\\\\n.exe c=\"D\"\"E\"");
    ASSERT_EQ(ControlCommandUtil::escapedFieldsToText(
                      { { "flag", true }, { "ids", QVariantList { 1, 3 } } }),
            "flag=1 ids=1,3");
}
