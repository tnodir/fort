#include "publisherscontroller.h"

#include <conf/confpublishermanager.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>

using namespace Fort;

PublishersController::PublishersController(QObject *parent) : BaseController(parent) { }

QString PublishersController::errorTitle() const
{
    return tr("Publisher Configuration Error");
}

bool PublishersController::trustPublisher(const Publisher &filePublisher)
{
    return trustFilePublisher(filePublisher, errorTitle());
}

bool PublishersController::trustFilePublisher(
        const Publisher &filePublisher, const QString &errorTitle)
{
    Publisher publisher = filePublisher;

    if (confPublisherManager()->addTrustedPublisher(publisher))
        return true;

    windowManager()->showErrorBox(tr("Failed to trust the publisher!"), errorTitle);

    return false;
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
