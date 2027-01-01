#pragma once

#include <googletest.h>

#include <common/fortconf.h>

#include <control/command/controlruletextutil.h>

class ControlRuleTextUtilTest : public Test
{
protected:
    static ProcessCommandResult validate(const QString &ruleText);
};

ProcessCommandResult ControlRuleTextUtilTest::validate(const QString &ruleText)
{
    ProcessCommandResult r;
    r.ok = ControlRuleTextUtil::validateRuleText(r, ruleText);

    return r;
}

TEST_F(ControlRuleTextUtilTest, valid)
{
    ASSERT_TRUE(validate("").ok);
    ASSERT_TRUE(validate("# comment\n1.1.1.1:tcp(443)\n").ok);
}

TEST_F(ControlRuleTextUtilTest, errorPlace)
{
    const struct
    {
        const char *text;
        const char *message;
    } tests[] = {
        { "prto(tcp)", "Line 1, column 1: Bad filter name: prto" },
        { "tcp(80)\n\n  1.1.1.1:prto(tcp)", "Line 3, column 11: Bad filter name: prto" },
        { "tcp(80)\nport ip(1)", "Line 2, column 6: Extra filter name: ip" },
        { "1.1.1.1:80:90\ntcp(1)", "Line 1, column 12: No filter name" },
        { "tcp(80)\n&", "Line 2, column 1: Bad symbol: &" },
        { "tcp(80)\n}", "Line 2, column 1: Unexpected symbol of list end" },
        { "tcp(80\n{", "Line 2, column 1: Unexpected end of values list" },
        { "tcp(80 90)", "Line 1, column 8: Unexpected end of values list" },
        { "path(\"a\nb\")", "Line 1, column 8: Unexpected end of value" },
        { "tcp(80)\ntcp(1,\n99999)", "Line 3, column 1: Bad Port (Port='99999' line='99999')" },
        { "area(bad)", "Line 1, column 6: Bad value (line='bad')" },
        { "{\ntcp(80)\n1.1.1.1.1\n}", "Line 3, column 1: Bad " },
    };

    for (const auto &test : tests) {
        const ProcessCommandResult r = validate(test.text);

        ASSERT_FALSE(r.ok) << test.text;
        ASSERT_EQ(r.errorCode, Control::ErrorInvalidArgument) << test.text;
        ASSERT_TRUE(r.errorMessage.startsWith(test.message)) << test.text << '\n'
                                                             << r.errorMessage.toStdString();
    }
}

TEST_F(ControlRuleTextUtilTest, errorHint)
{
    ASSERT_EQ(validate("udp(x)").hint, "Example: udp(53)");
    ASSERT_TRUE(validate("prto(tcp)").hint.startsWith("Filters: act, action, area, "));
}

TEST_F(ControlRuleTextUtilTest, examples)
{
    static const QString prefix("Example: ");

    for (int type = FORT_RULE_FILTER_TYPE_ADDRESS; type <= FORT_RULE_FILTER_TYPE_LIST_AND; ++type) {
        const QString hint = ControlRuleTextUtil::errorHint(qint8(type));
        ASSERT_TRUE(hint.startsWith(prefix)) << type;

        const ProcessCommandResult r = validate(hint.mid(prefix.size()));
        ASSERT_TRUE(r.ok) << hint.toStdString() << '\n' << r.errorMessage.toStdString();
    }
}
