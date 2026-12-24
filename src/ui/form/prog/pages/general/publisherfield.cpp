#include "publisherfield.h"

#include <QComboBox>

#include <algorithm>

#include <conf/confpublishermanager.h>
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

bool isSamePublisher(const Publisher &publisher, const Publisher &other)
{
    return publisher.signer == other.signer && publisher.roots == other.roots;
}
}

PublisherField::PublisherField(QWidget *parent) : QWidget(parent)
{
    setupUi();
}

Publisher PublisherField::publisher() const
{
    return m_publishers.value(m_comboPublisher->currentIndex() - 1);
}

void PublisherField::initialize(quint16 publisherId, bool isWildcard)
{
    m_isWildcard = isWildcard;
    m_knownPublishers = confPublisherManager()->publishers();
    m_filePublisher = {};

    const Publisher *currentPublisher = findPublisher(m_knownPublishers,
            [&](const Publisher &publisher) { return publisher.publisherId == publisherId; });

    m_currentPublisher = currentPublisher ? *currentPublisher : Publisher();

    fillComboPublisher(m_currentPublisher);
}

void PublisherField::setAppInfo(const AppInfo &appInfo, bool isWildcard)
{
    const Publisher filePublisher = appInfo.signPublisher();

    // Keep the open combo's list
    if (isWildcard == m_isWildcard && isSamePublisher(filePublisher, m_filePublisher))
        return;

    const Publisher selectPublisher = publisher();

    m_isWildcard = isWildcard;
    m_filePublisher = filePublisher;

    fillComboPublisher(selectPublisher);
}

void PublisherField::retranslateUi()
{
    fillComboPublisher(publisher());

    m_comboPublisher->setToolTip(tr("The file must be signed by the publisher"));
}

void PublisherField::setupUi()
{
    m_comboPublisher = ControlUtil::createComboBox();
    m_comboPublisher->setObjectName("comboPublisher");
    m_comboPublisher->setMinimumWidth(200);

    auto layout = ControlUtil::createHLayoutByWidgets({ m_comboPublisher, /*stretch*/ nullptr });

    this->setLayout(layout);
}

void PublisherField::fillComboPublisher(const Publisher &selectPublisher)
{
    m_publishers = m_isWildcard ? m_knownPublishers : exactPathPublishers();

    QStringList texts = { tr("None") };
    int selectIndex = 0;

    for (const Publisher &publisher : std::as_const(m_publishers)) {
        if (!selectPublisher.signer.isEmpty() && isSamePublisher(publisher, selectPublisher)) {
            selectIndex = texts.size();
        }
        texts.append(publisherText(publisher));
    }

    ControlUtil::setComboBoxTexts(m_comboPublisher, texts, selectIndex);
}

// The file's publisher and the current one
QVector<Publisher> PublisherField::exactPathPublishers() const
{
    QVector<Publisher> list;

    const Publisher filePublisher = knownFilePublisher();
    if (!filePublisher.signer.isEmpty()) {
        list.append(filePublisher);
    }

    if (m_currentPublisher.isValid() && !isSamePublisher(m_currentPublisher, filePublisher)) {
        list.append(m_currentPublisher);
    }

    return list;
}

// The known one by the file's signer; known by another root, it takes the file's root
Publisher PublisherField::knownFilePublisher() const
{
    const QString &fileSigner = m_filePublisher.signer;
    if (fileSigner.isEmpty())
        return {};

    const Publisher *knownPublisher = findPublisher(m_knownPublishers,
            [&](const Publisher &publisher) { return publisher.signer == fileSigner; });

    if (!knownPublisher)
        return m_filePublisher;

    Publisher publisher = *knownPublisher;

    if (!publisher.hasRoots(m_filePublisher.roots)) {
        publisher.roots = m_filePublisher.roots;
    }

    return publisher;
}

QString PublisherField::publisherText(const Publisher &publisher) const
{
    const QString text = confPublisherManager()->publisherText(publisher, m_filePublisher);

    return confPublisherManager()->isAnotherRoot(publisher) ? tr("%1 (another root)").arg(text)
                                                            : text;
}
