#pragma once

#include <QLabel>
#include <QTemporaryDir>
#include <QToolButton>

#include <googletest.h>
#include <inifilesettings.h>

#include <appinfo/appinfomanager.h>
#include <conf/confmanager.h>
#include <conf/inioptions.h>
#include <form/prog/pages/general/virustotalfield.h>
#include <manager/windowmanager.h>
#include <util/ioc/ioccontainer.h>
#include <virustotal/virustotalmanager.h>

namespace {

// The answers are given by the test
class FieldVirusTotalManager : public VirusTotalManager
{
public:
    FieldVirusTotalManager() : VirusTotalManager(":memory:") { }

    void checkFile(const QString &appPath, bool refresh) override
    {
        checks.append(appPath);
        isRefresh = refresh;
    }

    void finishCheck(const QString &appPath, const VirusTotalReport &report)
    {
        emit checkFinished(appPath, report);
    }

    void finishCheck(const QString &appPath, VirusTotalReport::Status status)
    {
        VirusTotalReport report;
        report.status = status;
        finishCheck(appPath, report);
    }

public:
    bool isRefresh = false; // of the last check

    QStringList checks;
};

class FieldAppInfoManager : public AppInfoManager
{
public:
    FieldAppInfoManager() : AppInfoManager(":memory:") { }

    bool lookupContentHash(const QString & /*appPath*/, QString *errorText) override
    {
        if (isLostByLookup) {
            emit contentHashLookupsLost();
        }

        *errorText = lookupError;
        return isLookupStarted;
    }

public:
    bool isLookupStarted = false;
    bool isLostByLookup = false;

    QString lookupError;
};

class FieldWindowManager : public WindowManager
{
public:
    void initialize() override { }

    void showErrorBox(const QString &text, const QString & /*title*/, QWidget * /*parent*/) override
    {
        errors.append(text);
    }

public:
    QStringList errors;
};

AppInfo fieldAppInfo(qint64 usn)
{
    AppInfo appInfo;
    appInfo.fileKey = { .usn = usn, .fileId = 1 };
    return appInfo;
}

}

class VirusTotalFieldTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    void setMode(IniOptions::VirusTotalMode mode);

    static QToolButton *checkButton(const VirusTotalField &field)
    {
        return field.findChild<QToolButton *>("btCheck");
    }
    static QLabel *reportLabel(const VirusTotalField &field)
    {
        return field.findChild<QLabel *>("labelReport");
    }

protected:
    QTemporaryDir m_tempDir;
    IocContainer m_ioc;

    IniFileSettings m_settings { m_tempDir.filePath("test.ini") };
    ConfManager m_confManager { ":memory:" };
    FieldAppInfoManager m_appInfoManager;
    FieldWindowManager m_windowManager;
    FieldVirusTotalManager m_manager;
};

void VirusTotalFieldTest::SetUp()
{
    m_ioc.pinToThread();

    m_ioc.set<FortSettings>(m_settings);
    m_ioc.set<ConfManager>(m_confManager);
    m_ioc.set<AppInfoManager>(m_appInfoManager);
    m_ioc.set<WindowManager>(m_windowManager);
    m_ioc.set<VirusTotalManager>(m_manager);
}

void VirusTotalFieldTest::TearDown() { }

void VirusTotalFieldTest::setMode(IniOptions::VirusTotalMode mode)
{
    m_settings.iniOpt().setVirusTotalMode(mode);
    m_settings.iniOpt().saveAndClear();

    emit m_confManager.iniChanged();

    QCoreApplication::processEvents();
}

TEST_F(VirusTotalFieldTest, modeOff)
{
    VirusTotalField field;
    field.initialize(/*autoCheck=*/true);
    field.setAppInfo(fieldAppInfo(1), "a");
    QCoreApplication::processEvents();

    ASSERT_FALSE(field.isHidden());
    ASSERT_TRUE(checkButton(field)->isHidden());
    ASSERT_TRUE(reportLabel(field)->isHidden());
    ASSERT_TRUE(m_manager.checks.isEmpty());

    setMode(IniOptions::VirusTotalByButton);
    ASSERT_FALSE(checkButton(field)->isHidden());
    ASSERT_FALSE(reportLabel(field)->isHidden());
    ASSERT_TRUE(m_manager.checks.isEmpty());

    setMode(IniOptions::VirusTotalAutoAlert);
    ASSERT_EQ(m_manager.checks, QStringList({ "a" }));

    setMode(IniOptions::VirusTotalOff);
    ASSERT_TRUE(reportLabel(field)->isHidden());
}

TEST_F(VirusTotalFieldTest, checkByButton)
{
    setMode(IniOptions::VirusTotalAutoAlert);

    VirusTotalField field;
    field.initialize(/*autoCheck=*/false);
    field.setAppInfo(fieldAppInfo(1), "a");
    QCoreApplication::processEvents();

    ASSERT_TRUE(m_manager.checks.isEmpty());
    ASSERT_TRUE(reportLabel(field)->text().isEmpty());

    // Asked by another window
    m_manager.finishCheck("a", VirusTotalReport::StatusNotFound);
    ASSERT_TRUE(reportLabel(field)->text().isEmpty());

    checkButton(field)->click();
    ASSERT_EQ(m_manager.checks, QStringList({ "a" }));
    ASSERT_TRUE(m_manager.isRefresh);

    const QString checkingText = reportLabel(field)->text();
    ASSERT_FALSE(checkingText.isEmpty());

    m_manager.finishCheck("b", VirusTotalReport::StatusNotFound);
    ASSERT_EQ(reportLabel(field)->text(), checkingText);

    VirusTotalReport report;
    report.status = VirusTotalReport::StatusFound;
    report.maliciousCount = 3;
    report.suspiciousCount = 2;
    report.totalCount = 72;
    m_manager.finishCheck("a", report);
    ASSERT_EQ(reportLabel(field)->text(), "Flagged by 5 of 72 engines");
    ASSERT_TRUE(reportLabel(field)->toolTip().startsWith("Malicious: 3, suspicious: 2"));
}

TEST_F(VirusTotalFieldTest, autoCheck)
{
    setMode(IniOptions::VirusTotalAutoAlert);

    VirusTotalField field;
    field.initialize(/*autoCheck=*/true);

    // Only the last file is checked, once
    field.setAppInfo({}, "a");
    field.setAppInfo({}, "b");
    QCoreApplication::processEvents();
    field.setAppInfo(fieldAppInfo(1), "b");
    QCoreApplication::processEvents();
    ASSERT_EQ(m_manager.checks, QStringList({ "b" }));
    ASSERT_FALSE(m_manager.isRefresh);

    m_manager.finishCheck("b", VirusTotalReport::StatusNotFound);
    const QString notFoundText = reportLabel(field)->text();

    field.setAppInfo(fieldAppInfo(1), "b");
    QCoreApplication::processEvents();
    ASSERT_EQ(reportLabel(field)->text(), notFoundText);
    ASSERT_EQ(m_manager.checks.size(), 1);

    // The file is replaced
    field.setAppInfo(fieldAppInfo(2), "b");
    ASSERT_NE(reportLabel(field)->text(), notFoundText);
    QCoreApplication::processEvents();
    ASSERT_EQ(m_manager.checks.size(), 2);

    // The next alerted program, then none
    field.initialize(/*autoCheck=*/true);
    field.setAppInfo(fieldAppInfo(2), "b");
    QCoreApplication::processEvents();
    ASSERT_EQ(m_manager.checks.size(), 3);

    field.initialize(/*autoCheck=*/true);
    field.setAppInfo({}, {});
    QCoreApplication::processEvents();
    ASSERT_EQ(m_manager.checks.size(), 3);
    ASSERT_TRUE(field.isHidden());
}

// The changed file's info comes during its check or after the answer
TEST_F(VirusTotalFieldTest, changedContent)
{
    setMode(IniOptions::VirusTotalByButton);

    VirusTotalField field;
    field.initialize(/*autoCheck=*/false);
    field.setAppInfo(fieldAppInfo(1), "a");
    field.setAppInfo(fieldAppInfo(2), "a");
    ASSERT_TRUE(m_manager.checks.isEmpty());

    checkButton(field)->click();
    const QString checkingText = reportLabel(field)->text();

    field.setAppInfo(fieldAppInfo(3), "a");
    ASSERT_EQ(reportLabel(field)->text(), checkingText);
    ASSERT_EQ(m_manager.checks.size(), 1);

    m_manager.finishCheck("a", VirusTotalReport::StatusNotFound);
    const QString notFoundText = reportLabel(field)->text();
    ASSERT_NE(notFoundText, checkingText);

    field.setAppInfo(fieldAppInfo(4), "a");
    ASSERT_EQ(reportLabel(field)->text(), checkingText);
    ASSERT_EQ(m_manager.checks.size(), 2);
    ASSERT_FALSE(m_manager.isRefresh);

    m_manager.finishCheck("a", VirusTotalReport::StatusNotFound);
    ASSERT_EQ(reportLabel(field)->text(), notFoundText);

    // Nothing is sent in the Off mode
    setMode(IniOptions::VirusTotalOff);
    field.setAppInfo(fieldAppInfo(5), "a");
    ASSERT_EQ(m_manager.checks.size(), 2);
    ASSERT_TRUE(reportLabel(field)->text().isEmpty());
}

// The file is checked again, when the key may be entered
TEST_F(VirusTotalFieldTest, enteredKey)
{
    setMode(IniOptions::VirusTotalAutoAlert);

    VirusTotalField field;
    field.initialize(/*autoCheck=*/true);
    field.setAppInfo(fieldAppInfo(1), "a");
    QCoreApplication::processEvents();
    ASSERT_EQ(m_manager.checks.size(), 1);

    m_manager.finishCheck("a", VirusTotalReport::StatusNone);
    ASSERT_FALSE(reportLabel(field)->text().isEmpty());

    setMode(IniOptions::VirusTotalAutoAlert);
    ASSERT_EQ(m_manager.checks.size(), 2);

    m_manager.finishCheck("a", VirusTotalReport::StatusNotFound);

    setMode(IniOptions::VirusTotalAutoAlert);
    ASSERT_EQ(m_manager.checks.size(), 2);
}

// Another client's lookup of the file doesn't open its report
TEST_F(VirusTotalFieldTest, failedReportLookup)
{
    VirusTotalField field;
    field.setAppInfo(fieldAppInfo(1), "a");

    auto btOpenReport = field.findChild<QToolButton *>("btOpenReport");

    btOpenReport->click();
    ASSERT_EQ(m_windowManager.errors, QStringList({ "Service requires the password" }));

    emit m_appInfoManager.lookupContentHashFinished("a", {});
    ASSERT_EQ(m_windowManager.errors.size(), 1);

    m_appInfoManager.lookupError = "Error";
    btOpenReport->click();
    ASSERT_EQ(m_windowManager.errors.size(), 2);
    ASSERT_EQ(m_windowManager.errors.last(), "Error");

    // The file can't be read
    m_appInfoManager.isLookupStarted = true;
    btOpenReport->click();
    ASSERT_EQ(m_windowManager.errors.size(), 2);

    emit m_appInfoManager.lookupContentHashFinished("a", {});
    ASSERT_EQ(m_windowManager.errors.size(), 3);

    emit m_appInfoManager.lookupContentHashFinished("a", {});
    ASSERT_EQ(m_windowManager.errors.size(), 3);

    // The service's connection is lost, when the answer isn't waited for
    emit m_appInfoManager.contentHashLookupsLost();
    ASSERT_EQ(m_windowManager.errors.size(), 3);

    // It's lost, when the answer is waited for
    btOpenReport->click();
    emit m_appInfoManager.contentHashLookupsLost();
    ASSERT_EQ(m_windowManager.errors.size(), 4);
    ASSERT_EQ(m_windowManager.errors.last(), "Service isn't available.");

    emit m_appInfoManager.contentHashLookupsLost();
    emit m_appInfoManager.lookupContentHashFinished("a", {});
    ASSERT_EQ(m_windowManager.errors.size(), 4);

    // It's lost by the lookup's call: told once
    m_appInfoManager.isLookupStarted = false;
    m_appInfoManager.isLostByLookup = true;
    btOpenReport->click();
    ASSERT_EQ(m_windowManager.errors.size(), 5);
    ASSERT_EQ(m_windowManager.errors.last(), "Service isn't available.");
}

TEST_F(VirusTotalFieldTest, statusTexts)
{
    setMode(IniOptions::VirusTotalByButton);

    VirusTotalField field;
    field.setAppInfo(fieldAppInfo(1), "a");

    QSet<QString> texts;
    for (int i = VirusTotalReport::StatusNone; i <= VirusTotalReport::StatusRefused; ++i) {
        checkButton(field)->click();
        m_manager.finishCheck("a", VirusTotalReport::Status(i));
        texts.insert(reportLabel(field)->text());
    }

    ASSERT_EQ(texts.size(), VirusTotalReport::StatusRefused + 1);
    ASSERT_FALSE(texts.contains(QString()));

    // The server's text is plain
    VirusTotalReport report;
    report.status = VirusTotalReport::StatusError;
    report.errorText = "<b>Error</b>";

    checkButton(field)->click();
    m_manager.finishCheck("a", report);
    ASSERT_TRUE(reportLabel(field)->toolTip().endsWith(report.errorText));
    ASSERT_FALSE(Qt::mightBeRichText(reportLabel(field)->toolTip()));

    // Fort's own request may be blocked by its filter
    report.status = VirusTotalReport::StatusNoAnswer;

    checkButton(field)->click();
    m_manager.finishCheck("a", report);
    ASSERT_TRUE(reportLabel(field)->toolTip().contains(report.errorText));
    ASSERT_TRUE(reportLabel(field)->toolTip().contains("FortFirewall.exe"));
}
