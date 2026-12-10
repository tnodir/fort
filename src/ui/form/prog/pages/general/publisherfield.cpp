#include "publisherfield.h"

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
}

Publisher PublisherField::publisher() const
{
    return m_isWildcard ? m_publisherSelector->publisher() : m_currentPublisher;
}

void PublisherField::initialize(const App &app, bool isWildcard)
{
    m_isWildcard = isWildcard;
    m_currentPublisher = confPublisherManager()->publisherById(app.publisherId);

    m_publisherSelector->setPublisher(m_currentPublisher);

    updateWildcard();
}

// The mask's publisher isn't taken for its exact path
void PublisherField::setWildcard(bool isWildcard)
{
    m_isWildcard = isWildcard;

    if (!isWildcard) {
        m_currentPublisher = {};
    }

    updateWildcard();
}

void PublisherField::setAppInfo(const AppInfo &appInfo)
{
    m_fileSignatureField->setAppInfo(appInfo);
}

void PublisherField::retranslateUi()
{
    m_publisherSelector->retranslateUi();
    m_fileSignatureField->retranslateUi();
}

void PublisherField::setupUi()
{
    m_publisherSelector = new PublisherSelector();

    m_fileSignatureField = new FileSignatureField();

    auto layout = ControlUtil::createHLayoutByWidgets(
            { m_publisherSelector, m_fileSignatureField }, /*margin=*/0);
    layout->setSpacing(6);
    layout->setStretchFactor(m_publisherSelector, 1);
    layout->setStretchFactor(m_fileSignatureField, 1);

    this->setLayout(layout);
}

void PublisherField::updateWildcard()
{
    m_publisherSelector->setVisible(m_isWildcard);
    m_fileSignatureField->setVisible(!m_isWildcard);
}
