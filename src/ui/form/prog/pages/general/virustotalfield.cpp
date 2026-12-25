#include "virustotalfield.h"

#include <QFrame>
#include <QToolButton>

#include <appinfo/appinfomanager.h>
#include <form/controls/controlutil.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <rpc/rpcmanager.h>
#include <util/osutil.h>

using namespace Fort;

VirusTotalField::VirusTotalField(QWidget *parent) : QWidget(parent)
{
    setupUi();

    setupController();
}

void VirusTotalField::setAppInfo(
        const AppInfo & /*appInfo*/, const QString &filePath, const QString &maskFilePath)
{
    updateMaskFilePath(maskFilePath);
    updateFilePath(filePath);

    this->setVisible(!m_filePath.isEmpty());
}

void VirusTotalField::retranslateUi()
{
    const QString openReportText = tr("Open VirusTotal Report");
    m_btOpenReport->setText(openReportText);
    m_btOpenReport->setToolTip(fileToolTip(openReportText));
}

void VirusTotalField::setupController()
{
    connect(appInfoManager(), &AppInfoManager::lookupContentHashFinished, this,
            &VirusTotalField::openReport);
    connect(appInfoManager(), &AppInfoManager::contentHashLookupsLost, this,
            &VirusTotalField::onReportLookupsLost);
}

void VirusTotalField::setupUi()
{
    m_btOpenReport =
            ControlUtil::createIconToolButton(":/icons/virustotal.png", [&] { lookupReport(); });
    m_btOpenReport->setObjectName("btOpenReport");

    auto layout = ControlUtil::createHLayoutByWidgets(
            { ControlUtil::createVSeparator(), m_btOpenReport }, /*margin=*/0);
    layout->setSpacing(0); // the flat buttons have their own margins

    this->setLayout(layout);

    // Shown by the file's path
    this->setVisible(false);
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
    setReportWaited(false);

    return true;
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

    windowManager()->showErrorBox(
            errorText.isEmpty() ? tr("Service requires the password") : errorText);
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

// The mask's path field doesn't show the file
QString VirusTotalField::fileToolTip(const QString &text) const
{
    return m_maskFilePath.isEmpty() ? text : text + "\n\n" + m_maskFilePath;
}
