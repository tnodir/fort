#pragma once

#include <QDir>
#include <QTemporaryDir>

#include <googletest.h>

#include <control/controlmanager.h>
#include <fortsettings.h>
#include <util/fileutil.h>
#include <util/ioc/ioccontainer.h>

class ControlManagerTest : public Test
{
protected:
    // The command line run by the client, without the running instance
    static ProcessCommandResult processClient(const QStringList &args);

    QTemporaryDir m_dir;
};

ProcessCommandResult ControlManagerTest::processClient(const QStringList &args)
{
    IocContainer ioc;
    ioc.pinToThread();

    FortSettings settings;
    settings.processArguments(QStringList { "fort", "-c" } + args);
    ioc.set<FortSettings>(settings);

    ControlManager controlManager;

    ProcessCommandResult r;
    r.ok = controlManager.processCommandClient(r);

    return r;
}

TEST_F(ControlManagerTest, outputFile)
{
    const QString filePath = m_dir.filePath("out.txt");

    const ProcessCommandResult r = processClient({ "help", "history", "-o", filePath });
    ASSERT_TRUE(r.ok);

    QString text;
    ASSERT_TRUE(FileUtil::readFile(filePath, text));
    ASSERT_EQ(text, r.errorMessage + '\n');
}

// The command isn't run, the error is written to the standard output
TEST_F(ControlManagerTest, outputFileFailed)
{
    const QString filePath = QDir(m_dir.path()).absoluteFilePath("missing/out.txt");

    ProcessCommandResult r = processClient({ "help", "history", "-o", filePath });

    ASSERT_FALSE(r.ok); // the exit code is 2
    ASSERT_EQ(r.errorCode, Control::ErrorFailed);
    ASSERT_EQ(r.errorMessage, "Cannot open the output file: " + filePath);

    r = processClient({ "help", "history", "--json", "-o", filePath });

    ASSERT_FALSE(r.ok);
    ASSERT_EQ(r.errorMessage,
            R"({"code":"failed","error":"Cannot open the output file: )" + filePath
                    + R"(","hint":"","ok":false})");
}
