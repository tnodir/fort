#pragma once

#include "tst_connfilter.h"

namespace {

struct PathRuleCase
{
    bool allowed;
    quint16 ruleId;
    const char *appPath;
    const char *procPath; // of the inherited Program's child process; nullptr: the Program's
};

}

class ConnFilterPathTest : public ConnFilterTest
{
protected:
    void writePathRules();
    void checkPathRules(std::initializer_list<PathRuleCase> cases);
};

void ConnFilterPathTest::writePathRules()
{
    const struct
    {
        const char *path;
        bool blocked;
        quint16 ruleId;
        const char *ruleText;
    } pathRules[] = {
        { "C:\\App\\block-name.exe", true, 1, "path(**\\ssh.exe)" },
        { "C:\\App\\block-prefix.exe", true, 2, "path(**\\Tools\\**)" },
        { "C:\\App\\block-folder.exe", true, 3, "path(*\\ssh.exe)" },
        { "C:\\App\\not-rule.exe", true, 4, "!path(**\\ssh.exe, **/git.exe):tcp(80)" },
        { "C:\\Tools\\**", true, 5, "path(**\\ssh.exe)" },
        { "C:\\App\\block-exact.exe", true, 6,
                "path(\"C:\\Program Files (x86)\\SSH Client\\ssh.exe\")" },
    };

    QList<Rule> rules;

    for (const auto &pr : pathRules) {
        App app = wildcardApp(pr.path);
        app.ruleSet = { pr.ruleId };
        m_apps << app;

        rules << Rule { .blocked = pr.blocked, .ruleId = pr.ruleId, .ruleText = pr.ruleText };
    }

    writeConf();
    writeRules(TestRuleList(rules));
}

void ConnFilterPathTest::checkPathRules(std::initializer_list<PathRuleCase> cases)
{
    for (const auto &c : cases) {
        const char *procPath = c.procPath ? c.procPath : c.appPath;

        FORT_CONF_META_CONN conn = connFilterConn("1.1.1.1");

        ASSERT_EQ(connFilterProc(c.appPath, procPath, conn) == DriverCommon::ConnFilterAllowed,
                c.allowed)
                << c.appPath << " " << procPath;
        ASSERT_EQ(conn.rule_id, c.ruleId) << c.appPath << " " << procPath;
    }
}

TEST_F(ConnFilterPathTest, inheritedRules)
{
    writePathRules();

    checkPathRules({
            // By the child process's own path
            { true, 0, "C:\\App\\block-name.exe", nullptr },
            { false, 1, "C:\\App\\block-name.exe", "C:\\Windows\\System32\\OpenSSH\\ssh.exe" },
            { false, 1, "C:\\App\\block-name.exe", "C:\\Windows\\System32\\OpenSSH\\SSH.EXE" },
            { true, 0, "C:\\App\\block-name.exe", "C:\\Windows\\System32\\cmd.exe" },
            // A prefix
            { false, 2, "C:\\App\\block-prefix.exe", "C:\\Tools\\Bin\\a.exe" },
            { true, 0, "C:\\App\\block-prefix.exe", "C:\\Tools2\\a.exe" },
            // "*" within a folder
            { false, 3, "C:\\App\\block-folder.exe", "C:\\ssh.exe" },
            { true, 0, "C:\\App\\block-folder.exe", "C:\\OpenSSH\\ssh.exe" },
            // Negated
            { false, 4, "C:\\App\\not-rule.exe", "C:\\Windows\\System32\\cmd.exe" },
            { true, 0, "C:\\App\\not-rule.exe", "C:\\Windows\\System32\\OpenSSH\\ssh.exe" },
            { true, 0, "C:\\App\\not-rule.exe", "C:\\Git\\bin\\git.exe" },
    });
}

TEST_F(ConnFilterPathTest, quotedPath)
{
    writePathRules();

    checkPathRules({
            // The exact path with the drive and spaces
            { false, 6, "C:\\App\\block-exact.exe",
                    "C:\\Program Files (x86)\\SSH Client\\ssh.exe" },
            { false, 6, "C:\\App\\block-exact.exe",
                    "C:\\PROGRAM FILES (X86)\\SSH CLIENT\\SSH.EXE" },
            { true, 0, "C:\\App\\block-exact.exe", "C:\\Program Files\\SSH Client\\ssh.exe" },
            { true, 0, "C:\\App\\block-exact.exe", "D:\\Program Files (x86)\\SSH Client\\ssh.exe" },
            { true, 0, "C:\\App\\block-exact.exe",
                    "C:\\Program Files (x86)\\SSH Client\\ssh.exe.bak" },
    });
}

TEST_F(ConnFilterPathTest, wildcardProgram)
{
    writePathRules();

    checkPathRules({
            { false, 5, "C:\\Tools\\ssh.exe", nullptr },
            { false, 5, "C:\\Tools\\OpenSSH\\ssh.exe", nullptr },
            { true, 0, "C:\\Tools\\git.exe", nullptr },
    });
}
