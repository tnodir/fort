#include "virustotalfield.h"

#include <QEvent>
#include <QFrame>
#include <QTimer>
#include <QToolButton>

#include <appinfo/appinfomanager.h>
#include <conf/confmanager.h>
#include <conf/inioptions.h>
#include <form/controls/controlutil.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <rpc/rpcmanager.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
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

void VirusTotalField::setAppInfo(
        const AppInfo &appInfo, const QString &filePath, const QString &maskFilePath)
{
    updateMaskFilePath(maskFilePath);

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
    const QString openReportText = tr("Open VirusTotal Report");
    m_btOpenReport->setText(openReportText);
    m_btOpenReport->setToolTip(fileToolTip(openReportText));

    retranslateCheckButton();
}

void VirusTotalField::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);

    if (event->type() == QEvent::PaletteChange) {
        updateCheckColor();
    }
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
    m_btOpenReport =
            ControlUtil::createIconToolButton(":/icons/virustotal.png", [&] { lookupReport(); });
    m_btOpenReport->setObjectName("btOpenReport");

    m_btCheck = ControlUtil::createFlatToolButton(
            ":/icons/magnifier.png", [&] { checkFile(/*refresh=*/true); });
    m_btCheck->setObjectName("btCheck");

    auto layout = ControlUtil::createHLayoutByWidgets(
            { ControlUtil::createVSeparator(), m_btOpenReport, m_btCheck }, /*margin=*/0);
    layout->setSpacing(0); // the flat buttons have their own margins

    this->setLayout(layout);

    // Shown by the file's path
    this->setVisible(false);

    updateMode();
}

void VirusTotalField::retranslateCheckButton()
{
    const QString text = checkText();

    m_btCheck->setIcon(
            IconCache::icon(isCheckFailed() ? ":/icons/error.png" : ":/icons/magnifier.png"));
    m_btCheck->setText(text);
    m_btCheck->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextOnly);
    m_btCheck->setToolTip(fileToolTip(checkToolTip()));

    updateCheckColor();
}

void VirusTotalField::updateCheckColor()
{
    QPalette palette;
    if (isFlagged()) {
        palette.setColor(QPalette::ButtonText, GuiUtil::redTextColor(this->palette()));
    }
    m_btCheck->setPalette(palette);
}

void VirusTotalField::updateMode()
{
    const bool isCheckEnabled = (ini().virusTotalMode() != IniOptions::VirusTotalOff);

    m_btCheck->setVisible(isCheckEnabled);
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

void VirusTotalField::updateMaskFilePath(const QString &maskFilePath)
{
    if (m_maskFilePath == maskFilePath)
        return;

    m_maskFilePath = maskFilePath;

    retranslateUi();
}

bool VirusTotalField::updateFilePath(const QString &filePath)
{
    if (m_filePath == filePath)
        return false;

    m_filePath = filePath;
    m_fileKey = {};
    setReportWaited(false);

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

    retranslateCheckButton();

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

    retranslateCheckButton();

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
    if (filePath != m_filePath)
        return;

    // The file's result asked for by another window or page is shown too, but not its failure
    if (m_checkState != CheckStarted && !report.isFileAnswer())
        return;

    m_checkState = CheckFinished;
    m_report = report;

    retranslateCheckButton();
}

void VirusTotalField::setReportWaited(bool v)
{
    m_isReportWaited = v;

    // A big file is hashed for seconds: by a repeated click it would be hashed again
    m_btOpenReport->setEnabled(!v);
}

void VirusTotalField::lookupReport()
{
    // It may be answered at once
    setReportWaited(true);

    QString errorText;
    if (appInfoManager()->lookupContentHash(m_filePath, &errorText))
        return;

    // The lost connection is told already
    if (!m_isReportWaited)
        return;

    // Else a later lookup by the others opens the report
    setReportWaited(false);

    windowManager()->showErrorBox(errorText.isEmpty()
                    ? VirusTotalReport::tr("Service requires the password")
                    : errorText);
}

void VirusTotalField::openReport(const QString &filePath, const QByteArray &contentHash)
{
    if (!m_isReportWaited || filePath != m_filePath)
        return;

    setReportWaited(false);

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

    setReportWaited(false);

    windowManager()->showErrorBox(RpcManager::tr("Service isn't available."));
}

bool VirusTotalField::isCheckFailed() const
{
    return m_checkState == CheckFinished && !m_report.isFileAnswer();
}

bool VirusTotalField::isFlagged() const
{
    return m_checkState == CheckFinished && m_report.isFlagged();
}

QString VirusTotalField::checkText() const
{
    if (m_checkState == CheckStarted)
        return "…";

    // The failure is shown by the icon
    return (m_checkState == CheckFinished) ? m_report.resultText() : QString();
}

QString VirusTotalField::checkToolTip() const
{
    const QString text =
            tr("Ask VirusTotal about the file by its SHA-256: the file isn't sent.\n"
               "\n"
               "The current file at this path is checked, not the running process's image.\n"
               "The engines' result is kept for 7 days: it isn't requested again earlier.");

    const QString details = checkDetails();

    return details.isEmpty() ? text : details + "\n\n" + text;
}

QString VirusTotalField::checkDetails() const
{
    switch (m_checkState) {
    case CheckStarted:
        return tr("Checking…") + '\n'
                + tr("Up to 4 requests are sent per minute:\n"
                     "the answer may come in a few minutes.");
    case CheckFinished:
        return m_report.fullText();
    default:
        return {};
    }
}

// The mask's path field doesn't show the file
QString VirusTotalField::fileToolTip(const QString &text) const
{
    return m_maskFilePath.isEmpty() ? text : text + "\n\n" + m_maskFilePath;
}
