#include "virustotalfield.h"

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

void VirusTotalField::setAppInfo(const AppInfo & /*appInfo*/, const QString &filePath)
{
    updateFilePath(filePath);

    this->setVisible(!m_filePath.isEmpty());
}

void VirusTotalField::retranslateUi()
{
    m_btOpenReport->setText(tr("Open VirusTotal Report"));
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
    m_btOpenReport = ControlUtil::createFlatToolButton(":/icons/link.png", [&] { lookupReport(); });
    m_btOpenReport->setObjectName("btOpenReport");

    auto layout = ControlUtil::createHLayoutByWidgets({ m_btOpenReport, /*stretch*/ nullptr });

    this->setLayout(layout);

    // Shown by the file's path
    this->setVisible(false);
}

bool VirusTotalField::updateFilePath(const QString &filePath)
{
    if (m_filePath == filePath)
        return false;

    m_filePath = filePath;
    m_isReportWaited = false;

    return true;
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
