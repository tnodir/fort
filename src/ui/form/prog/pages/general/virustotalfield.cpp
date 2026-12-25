#include "virustotalfield.h"

#include <QLabel>
#include <QTimer>
#include <QToolButton>

#include <appinfo/appinfomanager.h>
#include <conf/confmanager.h>
#include <conf/inioptions.h>
#include <form/controls/controlutil.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <rpc/rpcmanager.h>
#include <util/dateutil.h>
#include <util/osutil.h>
#include <virustotal/virustotalmanager.h>

using namespace Fort;

namespace {

// The answer may be another one by the changed key
bool isKeyRequired(const VirusTotalReport &report)
{
    return report.status == VirusTotalReport::StatusNone
            || report.status == VirusTotalReport::StatusKeyRejected;
}

QString localeUnixTime(qint64 unixTime)
{
    return DateUtil::localeDateTime(QDateTime::fromSecsSinceEpoch(unixTime));
}

}

VirusTotalField::VirusTotalField(QWidget *parent) : QWidget(parent)
{
    setupUi();

    setupController();
}

void VirusTotalField::initialize(bool autoCheck)
{
    m_autoCheck = autoCheck;

    // The file's path is set anew
    updateFilePath({});
}

void VirusTotalField::setAppInfo(const AppInfo &appInfo, const QString &filePath)
{
    const bool isPathChanged = updateFilePath(filePath);
    const bool isContentChanged = updateFileKey(appInfo.fileKey);

    if (isPathChanged) {
        resetCheck();
    } else if (isContentChanged) {
        recheckFile();
    }

    this->setVisible(!m_filePath.isEmpty());
}

void VirusTotalField::retranslateUi()
{
    m_btOpenReport->setText(tr("Open VirusTotal Report"));

    m_btCheck->setText(tr("Check"));
    m_btCheck->setToolTip(tr("Ask VirusTotal about the file by its SHA-256: the file isn't sent"));

    retranslateLabelReport();
}

void VirusTotalField::setupController()
{
    connect(appInfoManager(), &AppInfoManager::lookupContentHashFinished, this,
            &VirusTotalField::openReport);
    connect(appInfoManager(), &AppInfoManager::contentHashLookupsLost, this,
            &VirusTotalField::onReportLookupsLost);

    connect(virusTotalManager(), &VirusTotalManager::checkFinished, this,
            &VirusTotalField::onCheckFinished);

    connect(confManager(), &ConfManager::iniChanged, this, &VirusTotalField::onIniChanged);
}

void VirusTotalField::setupUi()
{
    m_btOpenReport = ControlUtil::createFlatToolButton(":/icons/link.png", [&] { lookupReport(); });
    m_btOpenReport->setObjectName("btOpenReport");

    m_btCheck = ControlUtil::createFlatToolButton(
            ":/icons/magnifier.png", [&] { checkFile(/*refresh=*/true); });
    m_btCheck->setObjectName("btCheck");

    m_labelReport = ControlUtil::createLabel();
    m_labelReport->setObjectName("labelReport");

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_btOpenReport, m_btCheck, m_labelReport, /*stretch*/ nullptr });

    this->setLayout(layout);

    // Shown by the file's path
    this->setVisible(false);

    updateMode();
}

void VirusTotalField::retranslateLabelReport()
{
    m_labelReport->setText(checkText());
    m_labelReport->setToolTip(reportToolTip());
}

void VirusTotalField::updateMode()
{
    const bool isCheckEnabled = (ini().virusTotalMode() != IniOptions::VirusTotalOff);

    m_btCheck->setVisible(isCheckEnabled);
    m_labelReport->setVisible(isCheckEnabled);
}

void VirusTotalField::onIniChanged()
{
    updateMode();

    if (m_checkState == CheckFinished && isKeyRequired(m_report)) {
        resetCheck();
    } else {
        autoCheckFile();
    }
}

bool VirusTotalField::updateFilePath(const QString &filePath)
{
    if (m_filePath == filePath)
        return false;

    m_filePath = filePath;
    m_fileKey = {};
    m_isReportWaited = false;

    return true;
}

// The report is of the file's content, while the path is the same
bool VirusTotalField::updateFileKey(const AppFileKey &fileKey)
{
    const bool isFileRead = (fileKey.fileId != 0);
    if (!isFileRead)
        return false;

    const bool isContentChanged = (m_fileKey.fileId != 0 && !m_fileKey.isSameContent(fileKey));

    m_fileKey = fileKey;

    return isContentChanged;
}

void VirusTotalField::resetCheck()
{
    m_checkState = CheckNone;
    m_report = {};

    retranslateLabelReport();

    autoCheckFile();
}

void VirusTotalField::autoCheckFile()
{
    if (!m_autoCheck || ini().virusTotalMode() != IniOptions::VirusTotalAutoAlert)
        return;

    // The page may be not initialized yet, and the service's result is waited for
    QTimer::singleShot(0, this, [&] {
        if (m_checkState == CheckNone && !m_filePath.isEmpty()) {
            checkFile();
        }
    });
}

void VirusTotalField::checkFile(bool refresh)
{
    // It may be finished at once
    m_checkState = CheckStarted;

    retranslateLabelReport();

    virusTotalManager()->checkFile(m_filePath, refresh);
}

// The shown answer is of the former content. The waited one stays: the file is hashed after
// its check is asked for, the changed file's info comes then too
void VirusTotalField::recheckFile()
{
    if (m_checkState != CheckFinished)
        return;

    if (ini().virusTotalMode() != IniOptions::VirusTotalOff) {
        checkFile();
    } else {
        resetCheck();
    }
}

void VirusTotalField::onCheckFinished(const QString &filePath, const VirusTotalReport &report)
{
    if (m_checkState != CheckStarted || filePath != m_filePath)
        return;

    m_checkState = CheckFinished;
    m_report = report;

    retranslateLabelReport();
}

void VirusTotalField::lookupReport()
{
    // It may be answered at once
    m_isReportWaited = true;

    QString errorText;
    if (appInfoManager()->lookupContentHash(m_filePath, &errorText))
        return;

    // The lost connection is told already
    if (!m_isReportWaited)
        return;

    // Else a later lookup by the others opens the report
    m_isReportWaited = false;

    windowManager()->showErrorBox(
            errorText.isEmpty() ? tr("Service requires the password") : errorText);
}

void VirusTotalField::openReport(const QString &filePath, const QByteArray &contentHash)
{
    if (!m_isReportWaited || filePath != m_filePath)
        return;

    m_isReportWaited = false;

    if (contentHash.isEmpty()) {
        windowManager()->showErrorBox(
                tr("Cannot read the file or it was changed meanwhile:") + '\n' + filePath);
        return;
    }

    OsUtil::openVirusTotalUrl(contentHash);
}

void VirusTotalField::onReportLookupsLost()
{
    if (!m_isReportWaited)
        return;

    m_isReportWaited = false;

    windowManager()->showErrorBox(RpcManager::tr("Service isn't available."));
}

QString VirusTotalField::checkText() const
{
    switch (m_checkState) {
    case CheckStarted:
        return tr("Checking…");
    case CheckFinished:
        return reportText();
    default:
        return {};
    }
}

QString VirusTotalField::reportText() const
{
    // Sync with enum VirusTotalReport::Status
    const QStringList texts = {
        tr("No API key"),
        detectionText(),
        tr("Unknown to VirusTotal"),
        tr("API key is rejected"),
        tr("Request limit is exceeded"),
        tr("Check failed"),
        tr("Check failed: no answer"),
        tr("Cannot read the file"),
        tr("Service requires the password"),
    };

    return texts.value(m_report.status);
}

QString VirusTotalField::detectionText() const
{
    if (!m_report.isAnalyzed()) {
        return tr("Not analyzed yet");
    }

    const int flaggedCount = m_report.maliciousCount + m_report.suspiciousCount;

    return tr("Flagged by %1 of %2 engines")
            .arg(QString::number(flaggedCount), QString::number(m_report.totalCount));
}

QString VirusTotalField::reportToolTip() const
{
    if (m_checkState != CheckFinished)
        return {};

    if (m_report.status == VirusTotalReport::StatusNone) {
        return tr("Enter the VirusTotal API key in the Options window");
    }

    if (!m_report.errorText.isEmpty()) {
        return errorToolTip();
    }

    QStringList lines;

    if (m_report.isAnalyzed()) {
        lines.append(tr("Malicious: %1, suspicious: %2")
                        .arg(QString::number(m_report.maliciousCount),
                                QString::number(m_report.suspiciousCount)));
    }

    if (m_report.analysisTime != 0) {
        lines.append(tr("Analyzed: %1").arg(localeUnixTime(m_report.analysisTime)));
    }

    // It may be kept from an earlier check
    if (m_report.validSecs() != 0) {
        lines.append(tr("Checked: %1").arg(localeUnixTime(m_report.checkTime)));
    }

    return lines.join('\n');
}

QString VirusTotalField::errorToolTip() const
{
    // The server's text isn't shown as a rich one: not on the first line
    QString text = tr("Error:") + '\n' + m_report.errorText;

    if (m_report.status == VirusTotalReport::StatusNoAnswer) {
        text += "\n\n" + tr("The request is sent by FortFirewall.exe: it must be allowed");
    }

    return text;
}
