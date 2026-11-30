#pragma once

#include <common/fortcountry.h>

#include "tst_connfilter.h"

namespace {

inline constexpr quint16 noCountryTable = 0;
inline constexpr quint16 countryFr = FORT_COUNTRY_CODE('F', 'R');
inline constexpr quint16 countryKz = FORT_COUNTRY_CODE('K', 'Z');
inline constexpr quint16 countryDe = FORT_COUNTRY_CODE('D', 'E');

struct CountryRuleCase
{
    bool allowed;
    quint16 country;
    quint16 ruleId;
    const char *appPath;
    const char *ip;
};

}

class ConnFilterCountryTest : public ConnFilterTest
{
protected:
    void writeCountryRules();
    void checkCountryRules(std::initializer_list<CountryRuleCase> cases);
};

void ConnFilterCountryTest::writeCountryRules()
{
    const struct
    {
        const char *path;
        bool blocked;
        quint16 ruleId;
        const char *ruleText;
    } countryRules[] = {
        { "C:\\App\\allow-rule.exe", false, 1, "country(kz, FR)" },
        { "C:\\App\\block-rule.exe", true, 2, "country(FR)" },
        { "C:\\App\\not-rule.exe", true, 3, "!country(FR)" },
        { "C:\\App\\not-allow-rule.exe", false, 4, "!country(FR)" },
        { "C:\\App\\or-rule.exe", false, 5, "country(FR)\n1.1.1.1" },
        { "C:\\App\\and-rule.exe", true, 6, "1.1.1.1:country(FR)" },
        { "C:\\App\\act-rule.exe", false, 7, "country(FR):act(block)" },
        { "C:\\App\\not-or-rule.exe", true, 8, "!{country(FR)\n1.1.1.1}" },
        { "C:\\App\\not-or-allow-rule.exe", false, 9, "!{country(FR)\n1.1.1.1}" },
        { "C:\\App\\not-or-and-rule.exe", true, 10, "!{3.3.3.3:country(FR)\n1.1.1.1}" },
        { "C:\\App\\not-or-act-rule.exe", true, 11, "!{country(FR):act(block)\n1.1.1.1}" },
        { "C:\\App\\not-or-sibling-act-rule.exe", false, 12, "!{country(FR)\n1.1.1.1}:act(block)" },
        { "C:\\App\\or-act-rule.exe", false, 13, "country(FR):act(block)\n1.1.1.1" },
        { "C:\\App\\or-sibling-act-rule.exe", true, 14, "{country(FR)\nact(block)}:act(allow)" },
    };

    QList<Rule> rules;

    for (const auto &cr : countryRules) {
        App app = wildcardApp(cr.path);
        app.ruleSet = { cr.ruleId };
        m_apps << app;

        rules << Rule { .blocked = cr.blocked, .ruleId = cr.ruleId, .ruleText = cr.ruleText };
    }

    writeConf();
    writeRules(TestRuleList(rules));
}

void ConnFilterCountryTest::checkCountryRules(std::initializer_list<CountryRuleCase> cases)
{
    for (const auto &c : cases) {
        FORT_CONF_META_CONN conn = connFilterConn(c.ip);
        conn.country = c.country;

        ASSERT_EQ(connAllowed(c.appPath, conn), c.allowed) << c.appPath << " " << c.ip;
        ASSERT_EQ(conn.rule_id, c.ruleId) << c.appPath << " " << c.ip;
    }
}

TEST_F(ConnFilterCountryTest, rulesNoTable)
{
    writeCountryRules();

    checkCountryRules({
            // No country matches
            { true, noCountryTable, 0, "C:\\App\\allow-rule.exe", "2.2.2.2" },
            { true, noCountryTable, 0, "C:\\App\\block-rule.exe", "2.2.2.2" },
            { true, noCountryTable, 0, "C:\\App\\and-rule.exe", "1.1.1.1" },
            { true, noCountryTable, 0, "C:\\App\\act-rule.exe", "2.2.2.2" },
            // A negated country matches
            { false, noCountryTable, 3, "C:\\App\\not-rule.exe", "2.2.2.2" },
            { true, noCountryTable, 4, "C:\\App\\not-allow-rule.exe", "2.2.2.2" },
            { false, noCountryTable, 8, "C:\\App\\not-or-rule.exe", "2.2.2.2" },
    });
}

TEST_F(ConnFilterCountryTest, rulesKnown)
{
    writeCountryRules();

    checkCountryRules({
            { true, countryFr, 1, "C:\\App\\allow-rule.exe", "2.2.2.2" },
            { true, countryKz, 1, "C:\\App\\allow-rule.exe", "2.2.2.2" },
            { true, countryDe, 0, "C:\\App\\allow-rule.exe", "2.2.2.2" },
            { true, countryDe, 0, "C:\\App\\block-rule.exe", "2.2.2.2" },
            { true, countryFr, 0, "C:\\App\\not-rule.exe", "2.2.2.2" },
            { false, countryDe, 3, "C:\\App\\not-rule.exe", "2.2.2.2" },
            { true, countryFr, 5, "C:\\App\\or-rule.exe", "2.2.2.2" },
            { true, countryDe, 0, "C:\\App\\and-rule.exe", "1.1.1.1" },
            { true, countryDe, 0, "C:\\App\\act-rule.exe", "2.2.2.2" },
            { true, countryFr, 0, "C:\\App\\not-or-rule.exe", "2.2.2.2" },
            { false, countryDe, 8, "C:\\App\\not-or-rule.exe", "2.2.2.2" },
            { true, countryDe, 9, "C:\\App\\not-or-allow-rule.exe", "2.2.2.2" },
            { true, countryFr, 0, "C:\\App\\not-or-and-rule.exe", "3.3.3.3" },
            { false, countryDe, 10, "C:\\App\\not-or-and-rule.exe", "3.3.3.3" },
            { true, countryFr, 0, "C:\\App\\not-or-sibling-act-rule.exe", "2.2.2.2" },
            { false, countryDe, 12, "C:\\App\\not-or-sibling-act-rule.exe", "2.2.2.2" },
            { true, countryDe, 13, "C:\\App\\or-act-rule.exe", "1.1.1.1" },
            { true, countryFr, 14, "C:\\App\\or-sibling-act-rule.exe", "2.2.2.2" },
            { false, countryDe, 14, "C:\\App\\or-sibling-act-rule.exe", "2.2.2.2" },
    });
}
