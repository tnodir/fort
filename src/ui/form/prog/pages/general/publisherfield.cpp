#include "publisherfield.h"

#include <QComboBox>
#include <QLabel>

#include <conf/confappmanager.h>
#include <form/controls/controlutil.h>
#include <fortglobal.h>

using namespace Fort;

namespace {

template<typename Predicate>
const Publisher *findPublisher(const QVector<Publisher> &publishers, Predicate pred)
{
    const auto it = std::find_if(publishers.begin(), publishers.end(), pred);

    return (it != publishers.end()) ? &(*it) : nullptr;
}

}

PublisherField::PublisherField(QWidget *parent) : QWidget(parent)
{
    setupUi();
}

bool PublisherField::hasPublisher() const
{
    return m_comboPublisher->currentIndex() > 0;
}

Publisher PublisherField::publisher() const
{
    return m_publishers.value(m_comboPublisher->currentIndex() - 1);
}

Publisher PublisherField::filePublisher() const
{
    const QString &fileSigner = m_filePublisher.signer;
    if (fileSigner.isEmpty())
        return {};

    const Publisher *knownPublisher = findPublisher(m_knownPublishers,
            [&](const Publisher &publisher) { return publisher.signer == fileSigner; });

    return knownPublisher ? *knownPublisher : m_filePublisher;
}

void PublisherField::initialize(quint16 publisherId)
{
    m_knownPublishers = confAppManager()->publishers();
    m_filePublisher = {};
    m_signStatus = AppInfo::SignNone;

    const Publisher *knownPublisher = findPublisher(m_knownPublishers,
            [&](const Publisher &publisher) { return publisher.publisherId == publisherId; });

    fillComboPublisher(knownPublisher ? knownPublisher->signer : QString());

    retranslateSignStatus();
}

void PublisherField::setAppInfo(const AppInfo &appInfo)
{
    const Publisher filePublisher = appInfo.signPublisher();

    // Keep the open combo's list
    if (appInfo.signStatus == m_signStatus && filePublisher.signer == m_filePublisher.signer)
        return;

    const QString signer = currentSigner();

    m_signStatus = appInfo.signStatus;
    m_filePublisher = filePublisher;

    fillComboPublisher(signer);

    retranslateSignStatus();
}

void PublisherField::retranslateUi()
{
    m_comboPublisher->setItemText(0, tr("None"));
    m_comboPublisher->setToolTip(tr("The file must be signed by the publisher"));

    retranslateSignStatus();
}

void PublisherField::setupUi()
{
    m_comboPublisher = ControlUtil::createComboBox();
    m_comboPublisher->setObjectName("comboPublisher");
    m_comboPublisher->setMinimumWidth(200);

    m_labelSignStatus = ControlUtil::createLabel();
    m_labelSignStatus->setObjectName("labelSignStatus");

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_comboPublisher, m_labelSignStatus, /*stretch*/ nullptr });

    this->setLayout(layout);
}

void PublisherField::retranslateSignStatus()
{
    m_labelSignStatus->setText(AppInfo::signStatusText(m_signStatus));
    m_labelSignStatus->setToolTip(m_filePublisher.subject);
}

void PublisherField::fillComboPublisher(const QString &selectSigner)
{
    m_publishers = m_knownPublishers;

    const QString &fileSigner = m_filePublisher.signer;
    const bool isFileKnown = findPublisher(m_publishers,
            [&](const Publisher &publisher) { return publisher.signer == fileSigner; });

    if (!(isFileKnown || fileSigner.isEmpty())) {
        m_publishers.prepend(m_filePublisher);
    }

    QStringList texts = { tr("None") };
    int selectIndex = 0;

    for (const Publisher &publisher : std::as_const(m_publishers)) {
        if (!selectSigner.isEmpty() && publisher.signer == selectSigner) {
            selectIndex = texts.size();
        }
        texts.append(publisher.name);
    }

    ControlUtil::setComboBoxTexts(m_comboPublisher, texts, selectIndex);
}

QString PublisherField::currentSigner() const
{
    return publisher().signer;
}
