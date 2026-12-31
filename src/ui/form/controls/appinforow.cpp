#include "appinforow.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>

#include <appinfo/appinfocache.h>
#include <appinfo/appinfoutil.h>
#include <fortglobal.h>
#include <util/guiutil.h>

#include "controlutil.h"

using namespace Fort;

AppInfoRow::AppInfoRow(const std::function<QString()> &appPathFunc, QWidget *parent) :
    QWidget(parent), m_appPathFunc(appPathFunc)
{
    setupUi();

    refresh();

    connect(appInfoCache(), &AppInfoCache::cacheChanged, this, &AppInfoRow::refresh);
}

void AppInfoRow::retranslateUi()
{
    m_btAppCopyPath->setToolTip(tr("Copy Path"));
    m_btAppOpenFolder->setToolTip(tr("Open Folder"));

    m_labelNoPublisher->setText(tr("No Publisher"));

    updatePublisherToolTip();
}

void AppInfoRow::setupUi()
{
    m_btAppCopyPath = ControlUtil::createIconToolButton(":/icons/page_copy.png");
    m_btAppCopyPath->setObjectName("btAppCopyPath");
    m_btAppOpenFolder = ControlUtil::createIconToolButton(":/icons/folder.png");
    m_btAppOpenFolder->setObjectName("btAppOpenFolder");

    m_lineAppPath = ControlUtil::createLineLabel();
    m_lineAppPath->setObjectName("lineAppPath");

    connect(m_btAppCopyPath, &QAbstractButton::clicked, this, &AppInfoRow::appCopyPath);
    connect(m_btAppOpenFolder, &QAbstractButton::clicked, this, &AppInfoRow::appOpenFolder);

    auto layout = ControlUtil::createHLayout();
    layout->addWidget(m_btAppCopyPath);
    layout->addWidget(m_btAppOpenFolder);
    layout->addWidget(m_lineAppPath, 1);
    layout->addLayout(setupProductLayout());

    setLayout(layout);
}

QLayout *AppInfoRow::setupProductLayout()
{
    const auto fontBold = GuiUtil::fontBold(QFont::DemiBold);

    m_iconCompany = ControlUtil::createIconLabel(":/icons/seal.png", QSize(16, 16));

    m_labelCompanyName = ControlUtil::createLabel();
    m_labelCompanyName->setObjectName("labelCompanyName");
    m_labelCompanyName->setFont(fontBold);

    m_labelNoPublisher = ControlUtil::createLabel();
    m_labelNoPublisher->setObjectName("labelNoPublisher");
    m_labelNoPublisher->setFont(fontBold);
    m_labelNoPublisher->setEnabled(false); // grayed

    m_labelSignStatus = ControlUtil::createLabel();
    m_labelSignStatus->setObjectName("labelSignStatus");

    m_labelProductName = ControlUtil::createLabel();
    m_labelProductName->setObjectName("labelProductName");
    m_labelProductName->setFont(GuiUtil::fontBold(QFont::Medium));

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_iconCompany, m_labelCompanyName, m_labelNoPublisher, m_labelSignStatus,
                    m_labelProductName },
            /*margin=*/0);
    layout->setStretchFactor(m_labelProductName, 1);

    return layout;
}

void AppInfoRow::refresh()
{
    const QString appPath = m_appPathFunc();
    const auto appInfo = appInfoCache()->appInfo(appPath, /*withSign=*/true);

    m_filePath = appInfo.filePath(appPath);

    m_lineAppPath->setText(appPath);

    updateProduct(appInfo);
}

void AppInfoRow::updateProduct(const AppInfo &appInfo)
{
    // Not for a file not read yet
    const bool isInfoRead = appInfo.isValid();
    const bool isSignValid = appInfo.isSignValid();
    const Publisher signPublisher = appInfo.signPublisher();

    const QString companyName = isSignValid ? signPublisher.name : appInfo.companyName;
    const bool hasCompanyName = !companyName.isEmpty();

    m_signerSubject = isSignValid ? signPublisher.subject : QString();

    m_iconCompany->setVisible(isInfoRead);
    m_iconCompany->setEnabled(hasCompanyName); // grayed without a company

    m_labelCompanyName->setVisible(hasCompanyName);
    m_labelCompanyName->setText(companyName);

    m_labelNoPublisher->setVisible(isInfoRead && !hasCompanyName);

    const QString signStatusText =
            isSignValid ? QString() : AppInfo::signStatusText(appInfo.signStatus);

    m_labelSignStatus->setVisible(!signStatusText.isEmpty());
    m_labelSignStatus->setText(signStatusText);

    const QString productText = appInfo.productText();

    m_labelProductName->setVisible(!productText.isEmpty());
    m_labelProductName->setText(productText);

    updatePublisherToolTip();
}

void AppInfoRow::updatePublisherToolTip()
{
    const QString publisherToolTip = m_signerSubject.isEmpty()
            ? tr("Publisher by the file's version info")
            : m_signerSubject;

    m_iconCompany->setToolTip(publisherToolTip);
    m_labelCompanyName->setToolTip(publisherToolTip);
    m_labelNoPublisher->setToolTip(publisherToolTip);
}

void AppInfoRow::appCopyPath()
{
    GuiUtil::setClipboardData(m_lineAppPath->text());
}

void AppInfoRow::appOpenFolder()
{
    AppInfoUtil::openFolder(m_filePath);
}
