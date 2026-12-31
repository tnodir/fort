#pragma once

#include <QTemporaryDir>
#include <QTextDocument>
#include <QToolButton>

#include <googletest.h>
#include <inifilesettings.h>

#include <appinfo/appinfomanager.h>
#include <conf/confmanager.h>
#include <conf/inioptions.h>
#include <form/prog/pages/general/virustotalfield.h>
#include <manager/windowmanager.h>
#include <util/dateutil.h>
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
        ++lookupCount;

        if (isLostByLookup) {
            emit contentHashLookupsLost();
        }

        *errorText = lookupError;
        return isLookupStarted;
    }

public:
    bool isLookupStarted = false;
    bool isLostByLookup = false;

    int lookupCount = 0;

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

    static QToolButton *openReportButton(const VirusTotalField &field)
    {
        return field.findChild<QToolButton *>("btOpenReport");
    }
    static QToolButton *checkButton(const VirusTotalField &field)
    {
        return field.findChild<QToolButton *>("btCheck");
    }
    static QRgb buttonTextColor(const VirusTotalField &field)
    {
        return checkButton(field)->palette().color(QPalette::ButtonText).rgb();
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
    ASSERT_TRUE(m_manager.checks.isEmpty());

    setMode(IniOptions::VirusTotalByButton);
    ASSERT_FALSE(checkButton(field)->isHidden());
    ASSERT_TRUE(m_manager.checks.isEmpty());

    setMode(IniOptions::VirusTotalAutoAlert);
    ASSERT_EQ(m_manager.checks, QStringList({ "a" }));

    setMode(IniOptions::VirusTotalOff);
    ASSERT_TRUE(checkButton(field)->isHidden());
}

TEST_F(VirusTotalFieldTest, checkByButton)
{
    setMode(IniOptions::VirusTotalAutoAlert);

    VirusTotalField field;
    field.initialize(/*autoCheck=*/false);
    field.setAppInfo(fieldAppInfo(1), "a");
    QCoreApplication::processEvents();

    ASSERT_TRUE(m_manager.checks.isEmpty());
    ASSERT_TRUE(checkButton(field)->text().isEmpty());

    const QRgb defaultColor = buttonTextColor(field);

    checkButton(field)->click();
    ASSERT_EQ(m_manager.checks, QStringList({ "a" }));
    ASSERT_TRUE(m_manager.isRefresh);

    const QString checkingText = checkButton(field)->text();
    ASSERT_FALSE(checkingText.isEmpty());
    ASSERT_TRUE(checkButton(field)->toolTip().startsWith("Checking"));

    m_manager.finishCheck("b", VirusTotalReport::StatusNotFound);
    ASSERT_EQ(checkButton(field)->text(), checkingText);

    VirusTotalReport report;
    report.status = VirusTotalReport::StatusFound;
    report.maliciousCount = 3;
    report.suspiciousCount = 2;
    report.totalCount = 72;
    m_manager.finishCheck("a", report);
    ASSERT_EQ(checkButton(field)->text(), "5/72");
    const QRgb flaggedColor = buttonTextColor(field);
    ASSERT_NE(flaggedColor, defaultColor);

    // The theme is switched
    QPalette palette = field.palette();
    const bool isDark = palette.color(QPalette::WindowText).lightness() > 127;
    palette.setColor(QPalette::WindowText, isDark ? Qt::black : Qt::white);
    field.setPalette(palette);
    ASSERT_NE(buttonTextColor(field), flaggedColor);
    ASSERT_NE(buttonTextColor(field), defaultColor);
    field.setPalette({});
    ASSERT_EQ(buttonTextColor(field), flaggedColor);
    ASSERT_TRUE(checkButton(field)->toolTip().startsWith(
            "Flagged by 5 of 72 engines\nMalicious: 3, suspicious: 2"));

    // The flagged file is checked again
    checkButton(field)->click();
    ASSERT_EQ(buttonTextColor(field), defaultColor);

    report.maliciousCount = 0;
    report.suspiciousCount = 0;
    m_manager.finishCheck("a", report);
    ASSERT_EQ(checkButton(field)->text(), "0/72");
    ASSERT_EQ(buttonTextColor(field), defaultColor);

    // No engine's verdict yet
    checkButton(field)->click();
    report.totalCount = 0;
    m_manager.finishCheck("a", report);
    ASSERT_EQ(checkButton(field)->text(), "?");
    ASSERT_TRUE(checkButton(field)->toolTip().startsWith("Not analyzed yet\n"));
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
    const QString notFoundText = checkButton(field)->text();

    field.setAppInfo(fieldAppInfo(1), "b");
    QCoreApplication::processEvents();
    ASSERT_EQ(checkButton(field)->text(), notFoundText);
    ASSERT_EQ(m_manager.checks.size(), 1);

    // The file is replaced
    field.setAppInfo(fieldAppInfo(2), "b");
    ASSERT_NE(checkButton(field)->text(), notFoundText);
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
    const QString checkingText = checkButton(field)->text();

    field.setAppInfo(fieldAppInfo(3), "a");
    ASSERT_EQ(checkButton(field)->text(), checkingText);
    ASSERT_EQ(m_manager.checks.size(), 1);

    m_manager.finishCheck("a", VirusTotalReport::StatusNotFound);
    const QString notFoundText = checkButton(field)->text();
    ASSERT_NE(notFoundText, checkingText);

    field.setAppInfo(fieldAppInfo(4), "a");
    ASSERT_EQ(checkButton(field)->text(), checkingText);
    ASSERT_EQ(m_manager.checks.size(), 2);
    ASSERT_FALSE(m_manager.isRefresh);

    m_manager.finishCheck("a", VirusTotalReport::StatusNotFound);
    ASSERT_EQ(checkButton(field)->text(), notFoundText);

    // Nothing is sent in the Off mode
    setMode(IniOptions::VirusTotalOff);
    field.setAppInfo(fieldAppInfo(5), "a");
    ASSERT_EQ(m_manager.checks.size(), 2);
    ASSERT_TRUE(checkButton(field)->text().isEmpty());
}

// The mask's file isn't in the path's field
// Asked for by another window or page
TEST_F(VirusTotalFieldTest, othersResult)
{
    setMode(IniOptions::VirusTotalByButton);

    VirusTotalField field;
    field.initialize(/*autoCheck=*/false);
    field.setAppInfo(fieldAppInfo(1), "a");

    const auto btCheck = checkButton(field);

    m_manager.finishCheck("b", VirusTotalReport::StatusNotFound);
    ASSERT_TRUE(btCheck->text().isEmpty());

    m_manager.finishCheck("a", VirusTotalReport::StatusNoAnswer);
    ASSERT_TRUE(btCheck->text().isEmpty());

    m_manager.finishCheck("a", VirusTotalReport::StatusNotFound);
    ASSERT_EQ(btCheck->text(), "?");

    // The failure doesn't replace the shown result
    m_manager.finishCheck("a", VirusTotalReport::StatusNoAnswer);
    ASSERT_EQ(btCheck->text(), "?");

    ASSERT_TRUE(m_manager.checks.isEmpty());
}

TEST_F(VirusTotalFieldTest, maskFile)
{
    setMode(IniOptions::VirusTotalAutoAlert);

    VirusTotalField field;
    field.initialize(/*autoCheck=*/true);
    field.setAppInfo(fieldAppInfo(1), "c:\\a.exe", "C:\\A.exe");
    QCoreApplication::processEvents();

    ASSERT_FALSE(field.isHidden());
    ASSERT_EQ(m_manager.checks, QStringList({ "c:\\a.exe" }));
    ASSERT_TRUE(openReportButton(field)->toolTip().endsWith("\nC:\\A.exe"));

    m_manager.finishCheck("c:\\a.exe", VirusTotalReport::StatusNotFound);
    ASSERT_TRUE(checkButton(field)->toolTip().startsWith("Unknown to VirusTotal\n"));
    ASSERT_TRUE(checkButton(field)->toolTip().endsWith("\nC:\\A.exe"));

    // The same file by its exact path keeps the result
    field.setAppInfo(fieldAppInfo(1), "c:\\a.exe");
    ASSERT_EQ(checkButton(field)->text(), "?");
    ASSERT_FALSE(openReportButton(field)->toolTip().contains("A.exe"));
    ASSERT_FALSE(checkButton(field)->toolTip().contains("A.exe"));

    // The mask without the alerted file
    field.setAppInfo({}, {});
    QCoreApplication::processEvents();
    ASSERT_TRUE(field.isHidden());
    ASSERT_EQ(m_manager.checks.size(), 1);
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
    ASSERT_TRUE(checkButton(field)->toolTip().startsWith("No API key\n"));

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

    auto btOpenReport = openReportButton(field);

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

// A file is hashed once, while its report is waited for
TEST_F(VirusTotalFieldTest, waitedReportLookup)
{
    VirusTotalField field;
    field.setAppInfo(fieldAppInfo(1), "a");

    auto btOpenReport = openReportButton(field);
    ASSERT_TRUE(btOpenReport->isEnabled());

    // Refused or timed out
    btOpenReport->click();
    ASSERT_EQ(m_appInfoManager.lookupCount, 1);
    ASSERT_TRUE(btOpenReport->isEnabled());

    m_appInfoManager.isLookupStarted = true;

    btOpenReport->click();
    btOpenReport->click();
    ASSERT_EQ(m_appInfoManager.lookupCount, 2);
    ASSERT_FALSE(btOpenReport->isEnabled());

    // Another file's hash, then the file's one
    emit m_appInfoManager.lookupContentHashFinished("b", {});
    ASSERT_FALSE(btOpenReport->isEnabled());
    emit m_appInfoManager.lookupContentHashFinished("a", {});
    ASSERT_TRUE(btOpenReport->isEnabled());

    btOpenReport->click();
    ASSERT_FALSE(btOpenReport->isEnabled());
    emit m_appInfoManager.contentHashLookupsLost();
    ASSERT_TRUE(btOpenReport->isEnabled());

    // The file's info doesn't end the wait, another path does
    btOpenReport->click();
    field.setAppInfo(fieldAppInfo(2), "a");
    ASSERT_FALSE(btOpenReport->isEnabled());
    field.setAppInfo(fieldAppInfo(1), "b");
    ASSERT_TRUE(btOpenReport->isEnabled());

    // The connection is lost by the lookup's call
    m_appInfoManager.isLookupStarted = false;
    m_appInfoManager.isLostByLookup = true;
    btOpenReport->click();
    ASSERT_TRUE(btOpenReport->isEnabled());
}

TEST_F(VirusTotalFieldTest, statusTexts)
{
    setMode(IniOptions::VirusTotalByButton);

    VirusTotalField field;
    field.setAppInfo(fieldAppInfo(1), "a");

    const qint64 checkIconKey = checkButton(field)->icon().cacheKey();

    QSet<QString> toolTips;
    for (int i = VirusTotalReport::StatusNone; i <= VirusTotalReport::StatusRefused; ++i) {
        checkButton(field)->click();
        m_manager.finishCheck("a", VirusTotalReport::Status(i));
        toolTips.insert(checkButton(field)->toolTip());

        // A failure is shown by the icon only
        const bool isAnswered =
                (i == VirusTotalReport::StatusFound || i == VirusTotalReport::StatusNotFound);
        ASSERT_EQ(checkButton(field)->text(), isAnswered ? "?" : "");
        ASSERT_EQ(checkButton(field)->toolButtonStyle(),
                isAnswered ? Qt::ToolButtonTextOnly : Qt::ToolButtonIconOnly);
        ASSERT_EQ(checkButton(field)->icon().cacheKey() == checkIconKey, isAnswered);
    }

    ASSERT_EQ(toolTips.size(), VirusTotalReport::StatusRefused + 1);

    // The server's text is plain
    VirusTotalReport report;
    report.status = VirusTotalReport::StatusError;
    report.errorText = "<b>Error</b>";

    checkButton(field)->click();
    m_manager.finishCheck("a", report);
    ASSERT_TRUE(checkButton(field)->toolTip().contains(report.errorText));
    ASSERT_FALSE(Qt::mightBeRichText(checkButton(field)->toolTip()));

    // The exceeded limit's pause
    report.status = VirusTotalReport::StatusLimitExceeded;
    report.retryTime = 1735000000;

    checkButton(field)->click();
    m_manager.finishCheck("a", report);
    ASSERT_TRUE(checkButton(field)->toolTip().contains(
            DateUtil::localeDateTime(QDateTime::fromSecsSinceEpoch(report.retryTime))));
    ASSERT_TRUE(checkButton(field)->toolTip().contains(report.errorText));
    ASSERT_FALSE(Qt::mightBeRichText(checkButton(field)->toolTip()));

    report.retryTime = 0;

    // Fort's own request may be blocked by its filter
    report.status = VirusTotalReport::StatusNoAnswer;

    checkButton(field)->click();
    m_manager.finishCheck("a", report);
    ASSERT_TRUE(checkButton(field)->toolTip().contains(report.errorText));
    ASSERT_TRUE(checkButton(field)->toolTip().contains("FortFirewall.exe"));
}
