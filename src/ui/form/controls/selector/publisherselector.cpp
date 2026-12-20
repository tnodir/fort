#include "publisherselector.h"

#include <appinfo/appinfo.h>
#include <conf/confpublishermanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/lineedit.h>
#include <fortglobal.h>

using namespace Fort;

PublisherSelector::PublisherSelector(QWidget *parent) : QWidget(parent)
{
    setupUi();
    setupController();
}

void PublisherSelector::setPublisher(const Publisher &publisher)
{
    m_publisher = publisher;

    updatePublisherName();

    emit publisherChanged();
}

void PublisherSelector::retranslateUi()
{
    m_editPublisherName->setPlaceholderText(tr("Publisher"));
    m_editPublisherName->setToolTip(tr("The file must be signed by the publisher") + "\n"
            + tr("Other publishers' files are blocked or asked,\n"
                 "the blocked ones are shown in Connections only")
            + "\n\n" + AppInfo::overwrittenFileText());
}

void PublisherSelector::refreshPublisher()
{
    confPublisherManager()->refreshPublisher(m_publisher);

    // Another publisher of the same name changes the text
    updatePublisherName();
}

void PublisherSelector::updatePublisherName()
{
    m_editPublisherName->setStartText(
            m_publisher.isValid() ? confPublisherManager()->publisherText(m_publisher) : QString());
}

void PublisherSelector::setupUi()
{
    m_editPublisherName = new LineEdit();
    m_editPublisherName->setObjectName("editPublisherName");
    m_editPublisherName->setFocusPolicy(Qt::NoFocus);
    m_editPublisherName->setContextMenuPolicy(Qt::PreventContextMenu);
    m_editPublisherName->setClearButtonEnabled(true);

    connect(m_editPublisherName, &QLineEdit::textEdited, this, [&](const QString &text) {
        if (text.isEmpty()) {
            setPublisher({});
        }
    });

    auto layout = ControlUtil::createHLayoutByWidgets({ m_editPublisherName }, /*margin=*/0);

    this->setLayout(layout);
}

void PublisherSelector::setupController()
{
    connect(confPublisherManager(), &ConfPublisherManager::publishersChanged, this,
            &PublisherSelector::refreshPublisher);
}
