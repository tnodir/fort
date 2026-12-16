#include "trustpublisherfield.h"

#include <QCheckBox>

#include <appinfo/appinfo.h>
#include <conf/confpublishermanager.h>
#include <conf/publisher.h>
#include <form/controls/controlutil.h>
#include <fortglobal.h>
#include <model/publisherlistmodel.h>

using namespace Fort;

TrustPublisherField::TrustPublisherField(QWidget *parent) : QWidget(parent)
{
    setupUi();
}

bool TrustPublisherField::isChecked() const
{
    return m_offered && m_isCovered && m_cbTrust->isChecked();
}

void TrustPublisherField::initialize(bool offered)
{
    m_offered = offered;

    m_cbTrust->setChecked(false);

    updateVisible();
}

void TrustPublisherField::setAppInfo(const AppInfo &appInfo, const QString &appPath)
{
    m_isCovered = appInfo.isSignValid() && !Publisher::isExcludedFile(appPath);
    m_isAnotherRoot = m_isCovered && confPublisherManager()->isAnotherRoot(appInfo.signPublisher());

    retranslateUi();

    updateVisible();
}

void TrustPublisherField::retranslateUi()
{
    if (m_isAnotherRoot) {
        m_cbTrust->setText(tr("Trust this publisher (another root)"));
        m_cbTrust->setToolTip(tr("The publisher is known by another root certificate:"
                                 " the file's root certificate is added to it")
                + "\n\n" + PublisherListModel::listedProgramsText());
    } else {
        m_cbTrust->setText(tr("Trust this publisher"));
        m_cbTrust->setToolTip(PublisherListModel::listedProgramsText());
    }
}

void TrustPublisherField::setupUi()
{
    m_cbTrust = ControlUtil::createCheckBox();
    m_cbTrust->setObjectName("cbTrustPublisher");

    auto layout = ControlUtil::createHLayoutByWidgets(
            { /*stretch*/ nullptr, m_cbTrust, /*stretch*/ nullptr });

    this->setLayout(layout);

    // Shown by the file's signature
    this->setVisible(false);
}

void TrustPublisherField::updateVisible()
{
    this->setVisible(m_offered && m_isCovered);
}
