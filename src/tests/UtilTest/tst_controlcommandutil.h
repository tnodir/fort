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
    QString errorMessage;

    ASSERT_TRUE(ControlCommandUtil::parseFieldArgs(
            { "set", "flag=1", "seconds=65535", "count=-2", "id=255", "name=B C=D", "ids=1,32" }, 1,
            map, errorMessage));

    ASSERT_EQ(map["flag"], QVariant(true));
    ASSERT_EQ(map["seconds"], QVariant::fromValue(quint16(65535)));
    ASSERT_EQ(map["count"], QVariant(-2));
    ASSERT_EQ(map["id"], QVariant::fromValue(quint8(255)));
    ASSERT_EQ(map["name"], QVariant("B C=D"));
    ASSERT_EQ(map["ids"], QVariant(QVariantList { 1, 32 }));
    ASSERT_EQ(ControlCommandUtil::idsMask(map["ids"]), 0x80000001);

    ASSERT_TRUE(ControlCommandUtil::parseFieldArgs({ "flag=false" }, 0, map, errorMessage));
    ASSERT_EQ(map["flag"], QVariant(false));

    ASSERT_TRUE(ControlCommandUtil::parseFieldArgs({ "name=", "ids=" }, 0, map, errorMessage));
    ASSERT_EQ(map["name"], QVariant(QString()));
    ASSERT_EQ(map["ids"], QVariant(QVariantList {}));
}

TEST_F(ControlCommandUtilTest, parseFieldArgsBad)
{
    const QStringList badArgs = { "flag", "=1", "unknown=1", "flag=2", "flag=yes", "seconds=65536",
        "seconds=-1", "count=1.5", "count=", "id=256", "ids=0", "ids=33", "ids=1,x" };

    for (const QString &arg : badArgs) {
        QVariantMap map = fields();
        QString errorMessage;

        ASSERT_FALSE(ControlCommandUtil::parseFieldArgs({ arg }, 0, map, errorMessage))
                << arg.toStdString();
        ASSERT_TRUE(errorMessage.endsWith(": " + arg)) << errorMessage.toStdString();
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
    QString errorMessage;

    ASSERT_EQ(ControlCommandUtil::nameIndex(fields(), "name", names, errorMessage), 0);
    ASSERT_TRUE(errorMessage.isEmpty());

    ASSERT_EQ(ControlCommandUtil::nameIndex({ { "name", "C" } }, "name", names, errorMessage), -1);
    ASSERT_EQ(errorMessage, "Invalid value: name=C");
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
