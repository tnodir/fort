#include "allowpublisherfield.h"

#include <QCheckBox>

#include <appinfo/appinfo.h>
#include <conf/publisher.h>
#include <form/controls/controlutil.h>

AllowPublisherField::AllowPublisherField(QWidget *parent) : QWidget(parent)
{
    setupUi();
}

bool AllowPublisherField::isChecked() const
{
    return m_offered && m_isCovered && m_cbAllow->isChecked();
}

void AllowPublisherField::initialize(bool offered)
{
    m_offered = offered;

    m_cbAllow->setChecked(false);

    updateVisible();
}

void AllowPublisherField::setAppInfo(const AppInfo &appInfo, const QString &appPath)
{
    m_isCovered = appInfo.isSignValid() && !Publisher::isExcludedFile(appPath);

    updateVisible();
}

void AllowPublisherField::retranslateUi()
{
    m_cbAllow->setText(tr("Allow all programs of this publisher"));
}

void AllowPublisherField::setupUi()
{
    m_cbAllow = ControlUtil::createCheckBox();
    m_cbAllow->setObjectName("cbAllowPublisher");

    auto layout = ControlUtil::createHLayoutByWidgets(
            { /*stretch*/ nullptr, m_cbAllow, /*stretch*/ nullptr });

    this->setLayout(layout);

    // Shown by the file's signature
    this->setVisible(false);
}

void AllowPublisherField::updateVisible()
{
    this->setVisible(m_offered && m_isCovered);
}
