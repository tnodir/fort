#include "publisherswindow.h"

#include <QHeaderView>
#include <QPushButton>
#include <QVBoxLayout>

#include <limits>

#include <appinfo/appinfocache.h>
#include <appinfo/apppathchecker.h>
#include <conf/confpublishermanager.h>
#include <form/controls/controlutil.h>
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

PublishersWindow::PublishersWindow(bool isSelect, QWidget *parent, Qt::WindowFlags f) :
    ListWindow(new PublishersController(), new PublisherListModel(), parent, f),
    m_isSelect(isSelect)
{
    publisherListModel()->setParent(this);

    setupController();
    setupTablePublishersHeader();
    setupListModelReset();

    if (m_isSelect) {
        setupSelectButtons();
    }

    initialize();

    setupFormWindow();
}

QString PublishersWindow::iniGroup() const
{
    return IniUser::publisherWindowGroup();
}

bool PublishersWindow::isDockable() const
{
    return this->windowType() != Qt::Dialog && ListWindow::isDockable();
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

bool PublishersWindow::selectPublisher(quint16 publisherId)
{
    const auto rows = publisherListModel()->rowsByIds({ publisherId });
    if (rows.isEmpty())
        return false;

    listView()->selectCell(rows.first().row);

    return true;
}

void PublishersWindow::addFilePublisher(const Publisher &filePublisher)
{
    const Publisher publisher = confPublisherManager()->publisherBySigner(filePublisher.signer);
    const bool isListed = selectPublisher(publisher.publisherId);

    if (confPublisherManager()->isAnotherRoot(filePublisher)) {
        trustFilePublisher(filePublisher);
    } else if (!isListed) {
        confirmTrustPublisher(filePublisher,
                tr("Add the publisher \"%1\"?")
                        .arg(confPublisherManager()->publisherText(filePublisher)));
    }
}

PublishersWindow *PublishersWindow::showPublishersDialog(bool isSelect, QWidget *parent)
{
    auto w = new PublishersWindow(isSelect, parent, Qt::Dialog);
    ControlUtil::deleteOnClose(w);

    w->setWindowModality(Qt::WindowModal);

    w->showWindow();

    return w;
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

void PublishersWindow::activateItem(int row)
{
    if (m_isSelect) {
        emitPublisherSelected(row);
    } else {
        editItem(row);
    }
}

void PublishersWindow::retranslateUi()
{
    ListWindow::retranslateUi();

    if (m_isSelect) {
        m_btOk->setText(tr("OK"));
        m_btCancel->setText(tr("Cancel"));
    }
}

void PublishersWindow::retranslateWindowTitle()
{
    this->setWindowTitle(m_isSelect ? tr("Select Publisher") : tr("Publishers"));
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

void PublishersWindow::setupListModelReset()
{
    connect(publisherListModel(), &TableItemModel::modelReset, this, [&] {
        if (m_resetPublisherId != 0 && selectPublisher(m_resetPublisherId)) {
            m_resetPublisherId = 0;
        }
    });
}

void PublishersWindow::setupSelectButtons()
{
    // OK
    m_btOk = ControlUtil::createButton(
            QString(), [&] { emitPublisherSelected(listCurrentIndex()); });
    m_btOk->setObjectName("btOk");
    m_btOk->setDefault(true);

    // Cancel
    m_btCancel = new QPushButton();
    m_btCancel->setObjectName("btCancel");
    connect(m_btCancel, &QAbstractButton::clicked, this, &QWidget::close);

    auto buttonsLayout = new QHBoxLayout();
    buttonsLayout->addWidget(m_btOk, 1, Qt::AlignRight);
    buttonsLayout->addWidget(m_btCancel);

    auto layout = static_cast<QBoxLayout *>(this->layout());
    layout->addWidget(ControlUtil::createHSeparator());
    layout->addLayout(buttonsLayout);
}

void PublishersWindow::emitPublisherSelected(int row)
{
    const auto &publisherRow = publisherListModel()->publisherRowAt(row);
    if (publisherRow.isNull())
        return;

    emit publisherSelected(publisherRow);

    this->close();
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
        trustPublisher(filePublisher);
        return;
    }

    confirmTrustPublisher(filePublisher,
            tr("Trust this publisher (another root)?\n\n"
               "The publisher \"%1\" is known by another root certificate:"
               " the file's root certificate is added to it.")
                    .arg(confPublisherManager()->publisherText(filePublisher)));
}

void PublishersWindow::confirmTrustPublisher(const Publisher &filePublisher, const QString &text)
{
    windowManager()->showConfirmBox(
            this, [this, filePublisher] { trustPublisher(filePublisher); }, text);
}

// The added publisher is selected, when it's listed
void PublishersWindow::trustPublisher(const Publisher &filePublisher)
{
    if (!ctrl()->trustPublisher(filePublisher))
        return;

    const quint16 publisherId =
            confPublisherManager()->publisherBySigner(filePublisher.signer).publisherId;

    if (!selectPublisher(publisherId)) {
        m_resetPublisherId = publisherId;
    }
}
