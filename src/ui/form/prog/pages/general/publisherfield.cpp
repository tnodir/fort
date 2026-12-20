#include "publisherfield.h"

#include <QCheckBox>

#include <conf/app.h>
#include <conf/confpublishermanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/selector/publisherselector.h>
#include <fortglobal.h>

#include "filesignaturefield.h"

using namespace Fort;

PublisherField::PublisherField(QWidget *parent) : QWidget(parent)
{
    setupUi();
    setupController();
}

Publisher PublisherField::publisher() const
{
    return (m_isWildcard || isTrustPublisher()) ? trustablePublisher() : Publisher();
}

bool PublisherField::isTrustPublisher() const
{
    if (!m_cbTrustPublisher->isChecked() || trustablePublisher().signer.isEmpty())
        return false;

    return m_isWildcard || m_isAsked;
}

void PublisherField::initialize(const App &app, bool isWildcard)
{
    m_isWildcard = isWildcard;
    m_signStatus = AppInfo::SignNone;
    m_filePublisher = {};
    m_currentPublisher = confPublisherManager()->publisherById(app.publisherId);

    m_publisherSelector->setPublisher(m_currentPublisher);
    m_cbTrustPublisher->setChecked(app.trustPublisher);

    updateWildcard();
}

// The mask's publisher isn't taken for its exact path
void PublisherField::setWildcard(bool isWildcard)
{
    m_isWildcard = isWildcard;

    if (!isWildcard) {
        resetPublisher();
    }

    updateWildcard();
}

void PublisherField::setAsked(bool isAsked)
{
    m_isAsked = isAsked;

    updateTrust();
}

void PublisherField::setAppInfo(const AppInfo &appInfo)
{
    const Publisher formerPublisher = trustablePublisher();

    m_signStatus = appInfo.signStatus;
    m_filePublisher = appInfo.signPublisher();

    m_fileSignatureField->setAppInfo(appInfo);

    // The trust isn't moved to another publisher by saving the other options
    if (!m_isWildcard && !isPublisherFile(formerPublisher)) {
        resetPublisher();
    }

    updateTrust();
}

void PublisherField::retranslateUi()
{
    m_publisherSelector->retranslateUi();
    m_fileSignatureField->retranslateUi();

    //: Trust the publisher
    m_cbTrustPublisher->setText(tr("Trust"));

    updateTrust();
}

void PublisherField::setupUi()
{
    m_publisherSelector = new PublisherSelector();

    m_fileSignatureField = new FileSignatureField();

    m_cbTrustPublisher = new QCheckBox();
    m_cbTrustPublisher->setObjectName("cbTrustPublisher");

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_cbTrustPublisher, m_publisherSelector, m_fileSignatureField }, /*margin=*/0);
    layout->setSpacing(6);
    layout->setStretchFactor(m_publisherSelector, 1);
    layout->setStretchFactor(m_fileSignatureField, 1);

    this->setLayout(layout);
}

void PublisherField::setupController()
{
    connect(m_publisherSelector, &PublisherSelector::publisherChanged, this,
            &PublisherField::updateTrust);

    // Added, edited, enabled or disabled in the Publishers window
    connect(confPublisherManager(), &ConfPublisherManager::publishersChanged, this,
            &PublisherField::refreshPublisher);
}

void PublisherField::refreshPublisher()
{
    const bool wasPublisherFile = !m_isWildcard && isPublisherFile(m_currentPublisher);

    confPublisherManager()->refreshPublisher(m_currentPublisher);

    // The file's root removed from the publisher isn't added back by saving the other options
    if (wasPublisherFile && !isPublisherFile(m_currentPublisher)) {
        resetPublisher();
    }

    retranslateUi();
}

void PublisherField::resetPublisher()
{
    m_currentPublisher = {};
    m_cbTrustPublisher->setChecked(false);
}

void PublisherField::updateWildcard()
{
    m_publisherSelector->setVisible(m_isWildcard);
    m_fileSignatureField->setVisible(!m_isWildcard);

    updateTrust();
}

// The checked state is kept for the Ask action
void PublisherField::updateTrust()
{
    m_cbTrustPublisher->setEnabled(m_isAsked && !trustablePublisher().signer.isEmpty());
    m_cbTrustPublisher->setToolTip(trustToolTip());
}

Publisher PublisherField::trustablePublisher() const
{
    if (m_isWildcard) {
        return m_publisherSelector->publisher();
    }

    return isFileSignerKnown() ? m_filePublisher : m_currentPublisher;
}

// Else the file isn't checked yet or its check failed
bool PublisherField::isFileSignerKnown() const
{
    return m_signStatus != AppInfo::SignNone && m_signStatus != AppInfo::SignError;
}

// The saved publisher waits for its file's check
bool PublisherField::isPublisherFile(const Publisher &publisher) const
{
    if (m_currentPublisher.isValid() && !isFileSignerKnown())
        return true;

    return publisher.signer == m_filePublisher.signer && publisher.hasRoots(m_filePublisher.roots);
}

QString PublisherField::trustToolTip() const
{
    const QString text = tr("With the Ask action: allow the connections without asking,\n"
                            "while the publisher is enabled in the Publishers window");

    const Publisher publisher = trustablePublisher();
    if (publisher.signer.isEmpty())
        return text;

    const quint16 publisherId =
            confPublisherManager()->publisherBySigner(publisher.signer).publisherId;
    const bool enabled = confPublisherManager()->isPublisherTrusted(publisherId);

    return text + "\n\n"
            + (enabled ? tr("The publisher is enabled now")
                       : tr("The publisher isn't enabled now"));
}
