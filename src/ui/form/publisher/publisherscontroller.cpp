#include "publisherscontroller.h"

#include <conf/confpublishermanager.h>
#include <fortglobal.h>

using namespace Fort;

PublishersController::PublishersController(QObject *parent) : BaseController(parent) { }

QString PublishersController::errorTitle() const
{
    return tr("Publisher Configuration Error");
}

bool PublishersController::trustPublisher(const Publisher &filePublisher)
{
    Publisher publisher = filePublisher;

    return checkResult(confPublisherManager()->addTrustedPublisher(publisher),
            tr("Failed to trust the publisher!"));
}

bool PublishersController::removePublisherRoots(const QString &signer, const QStringList &roots)
{
    // The dialog's roots may be stale
    Publisher publisher = confPublisherManager()->publisherBySigner(signer);
    publisher.removeRoots(roots);

    return checkResult(confPublisherManager()->updatePublisherRoots(publisher),
            tr("Cannot edit the publisher"));
}

void PublishersController::deleteTrustedPublisher(quint16 publisherId)
{
    checkResult(confPublisherManager()->deleteTrustedPublisher(publisherId),
            tr("Cannot delete the publisher"));
}
