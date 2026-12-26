#include "appproductrow.h"

#include <QHBoxLayout>
#include <QLabel>

#include <appinfo/appinfo.h>
#include <util/guiutil.h>

#include "controlutil.h"

AppProductRow::AppProductRow(QWidget *parent) : QWidget(parent)
{
    setupUi();
}

void AppProductRow::setProductNameClipped()
{
    m_labelProductName->setMinimumWidth(1);
}

void AppProductRow::setAppInfo(const AppInfo &appInfo)
{
    // Not for a file not read yet
    const bool isInfoRead = appInfo.isValid();
    const bool hasCompanyName = !appInfo.companyName.isEmpty();

    m_iconCompany->setVisible(isInfoRead);
    m_iconCompany->setEnabled(hasCompanyName); // grayed without a company

    m_labelCompanyName->setVisible(hasCompanyName);
    m_labelCompanyName->setText(appInfo.companyName);

    m_labelNoPublisher->setVisible(isInfoRead && !hasCompanyName);

    m_labelProductName->setVisible(!appInfo.productName.isEmpty());
    m_labelProductName->setText(appInfo.productName + ' ' + appInfo.productVersion);
    m_labelProductName->setToolTip(m_labelProductName->text()); // may be clipped
}

void AppProductRow::retranslateUi()
{
    m_labelNoPublisher->setText(tr("No Publisher"));

    const QString publisherToolTip = tr("Publisher by the file's version info");

    m_iconCompany->setToolTip(publisherToolTip);
    m_labelCompanyName->setToolTip(publisherToolTip);
    m_labelNoPublisher->setToolTip(publisherToolTip);
}

void AppProductRow::setupUi()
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

    m_labelProductName = ControlUtil::createLabel();
    m_labelProductName->setObjectName("labelProductName");
    m_labelProductName->setFont(GuiUtil::fontBold(QFont::Medium));

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_iconCompany, m_labelCompanyName, m_labelNoPublisher, m_labelProductName },
            /*margin=*/0);
    layout->setStretchFactor(m_labelProductName, 1);

    setLayout(layout);
}
