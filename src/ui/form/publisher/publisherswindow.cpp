#include "publisherswindow.h"

#include <QHeaderView>

#include <limits>

#include <appinfo/appinfocache.h>
#include <appinfo/apppathchecker.h>
#include <conf/confpublishermanager.h>
#include <form/controls/tableview.h>
#include <form/dialog/dialogutil.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/publisherlistmodel.h>
#include <user/iniuser.h>
#include <util/fileutil.h>

#include "publishereditdialog.h"
#include "publisherscontroller.h"

using namespace Fort;

namespace {

inline constexpr int PUBLISHERS_HEADER_VERSION = 1;

}

PublishersWindow::PublishersWindow(QWidget *parent) :
    ListWindow(new PublishersController(), new PublisherListModel(), parent)
{
    publisherListModel()->setParent(this);

    setupController();
    setupTablePublishersHeader();

    initialize();

    setupFormWindow(iniUser());
}

QString PublishersWindow::iniGroup() const
{
    return IniUser::publisherWindowGroup();
}

PublishersController *PublishersWindow::ctrl() const
{
    return static_cast<PublishersController *>(ListWindow::ctrl());
}

PublisherListModel *PublishersWindow::publisherListModel() const
{
    return static_cast<PublisherListModel *>(listModel());
}

void PublishersWindow::saveWindowState(bool /*wasVisible*/)
{
    saveListWindowState("publishersHeader", PUBLISHERS_HEADER_VERSION);
}

void PublishersWindow::restoreWindowState()
{
    restoreListWindowState("publishersHeader", PUBLISHERS_HEADER_VERSION, QSize(800, 400));
}

int PublishersWindow::listMaxCount() const
{
    return std::numeric_limits<quint16>::max();
}

bool PublishersWindow::isItemRemovable(int row) const
{
    const auto &publisherRow = publisherListModel()->publisherRowAt(row);

    return !Publisher::isKnownSigner(publisherRow.signer);
}

QString PublishersWindow::removeConfirmText() const
{
    return tr("Are you sure to remove selected publisher?");
}

void PublishersWindow::addNewItem()
{
    const auto filePath = DialogUtil::getOpenFileName(tr("Select a file signed by the publisher"),
            QString(), tr("Programs (*.exe);;All files (*.*)"));

    if (filePath.isEmpty())
        return;

    m_pathChecker->checkPath(FileUtil::normalizePath(filePath));
}

void PublishersWindow::editItem(int row)
{
    const auto &publisherRow = publisherListModel()->publisherRowAt(row);
    if (publisherRow.isNull())
        return;

    openItemEditDialog(m_formPublisherEdit, ctrl(), publisherRow);
}

void PublishersWindow::deleteItem(int row)
{
    const auto &publisherRow = publisherListModel()->publisherRowAt(row);
    if (publisherRow.isNull())
        return;

    ctrl()->deleteTrustedPublisher(publisherRow.publisherId);
}

void PublishersWindow::retranslateWindowTitle()
{
    this->setWindowTitle(tr("Publishers"));
}

void PublishersWindow::setupController()
{
    connect(appInfoCache(), &AppInfoCache::cacheChanged, this,
            &PublishersWindow::checkSelectedFile);

    setupPathChecker();
}

void PublishersWindow::setupPathChecker()
{
    m_pathChecker = new AppPathChecker(this);

    connect(m_pathChecker, &AppPathChecker::pathChecked, this, &PublishersWindow::onPathChecked);
}

void PublishersWindow::setupTablePublishersHeader()
{
    auto header = listView()->horizontalHeader();

    header->setSectionResizeMode(int(PublisherListColumn::Name), QHeaderView::Interactive);
    header->setSectionResizeMode(int(PublisherListColumn::Subject), QHeaderView::Interactive);
    header->setStretchLastSection(true);

    header->resizeSection(int(PublisherListColumn::Name), 250);
    header->resizeSection(int(PublisherListColumn::Subject), 350);
}

void PublishersWindow::onPathChecked()
{
    const QString filePath = m_pathChecker->filePath();
    if (filePath.isEmpty()) {
        showSignError(AppInfo::SignError);
        return;
    }

    appInfoCache()->lookupSignInfo(filePath);

    checkSelectedFile();
}

void PublishersWindow::checkSelectedFile()
{
    const QString filePath = m_pathChecker->filePath();
    if (filePath.isEmpty())
        return;

    AppInfo appInfo;
    if (appInfoCache()->lookupAppInfo(filePath, appInfo, /*withSign=*/true))
        return;

    m_pathChecker->setPath({});

    if (!appInfo.isSignValid()) {
        // Not checked by the ended lookup: the Service has no access to the file
        showSignError(appInfo.isSignChecked() ? appInfo.signStatus : AppInfo::SignError);
        return;
    }

    trustFilePublisher(appInfo.signPublisher());
}

void PublishersWindow::showSignError(AppInfo::SignStatus signStatus)
{
    windowManager()->showErrorBox(
            tr("The file has no valid signature: %1").arg(AppInfo::signStatusText(signStatus)));
}

void PublishersWindow::trustFilePublisher(const Publisher &filePublisher)
{
    if (!confPublisherManager()->isAnotherRoot(filePublisher)) {
        ctrl()->trustPublisher(filePublisher);
        return;
    }

    windowManager()->showConfirmBox(
            this, [this, filePublisher] { ctrl()->trustPublisher(filePublisher); },
            tr("Trust this publisher (another root)?\n\n"
               "The publisher \"%1\" is known by another root certificate:"
               " the file's root certificate is added to it.")
                    .arg(confPublisherManager()->publisherText(filePublisher)));
}
