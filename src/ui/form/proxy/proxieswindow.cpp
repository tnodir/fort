#include "proxieswindow.h"

#include <QBoxLayout>
#include <QHeaderView>
#include <QLabel>

#include <conf/confproxymanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/tableview.h>
#include <form/dialog/dialogutil.h>
#include <fortglobal.h>
#include <model/proxylistmodel.h>
#include <proxy/proxymanager.h>
#include <user/iniuser.h>
#include <util/conf/confutil.h>

#include "proxiescontroller.h"
#include "proxyeditdialog.h"

using namespace Fort;

namespace {

inline constexpr int PROXIES_HEADER_VERSION = 2;

}

ProxiesWindow::ProxiesWindow(QWidget *parent) :
    ListWindow(new ProxiesController(), proxyListModel(), parent)
{
    setupHeader();
    setupTableProxiesHeader();

    initialize();

    setupFormWindow(iniUser());
}

QString ProxiesWindow::iniGroup() const
{
    return IniUser::proxyWindowGroup();
}

ProxiesController *ProxiesWindow::ctrl() const
{
    return static_cast<ProxiesController *>(ListWindow::ctrl());
}

void ProxiesWindow::saveWindowState(bool /*wasVisible*/)
{
    saveListWindowState("proxiesHeader", PROXIES_HEADER_VERSION);
}

void ProxiesWindow::restoreWindowState()
{
    restoreListWindowState("proxiesHeader", PROXIES_HEADER_VERSION, QSize(900, 600));
}

ProxyEditDialog *ProxiesWindow::showProxyEditDialog(int proxyId, QWidget *parent)
{
    auto ctrl = new ProxiesController();

    auto w = new ProxyEditDialog(ctrl, parent);
    ControlUtil::deleteOnClose(w);

    ctrl->setParent(w);

    // Initialize the Proxy edit dialog
    {
        Proxy proxy;
        confProxyManager()->loadProxyById(proxy, proxyId);
        w->initialize(proxy);
    }

    DialogUtil::showDialog(w);

    return w;
}

int ProxiesWindow::listMaxCount() const
{
    return ConfUtil::proxyMaxCount();
}

QString ProxiesWindow::removeConfirmText() const
{
    return tr("Are you sure to remove selected proxy?");
}

void ProxiesWindow::addNewItem()
{
    openItemEditDialog(m_formProxyEdit, ctrl(), ProxyRow());
}

void ProxiesWindow::editItem(int row)
{
    const auto &proxyRow = proxyListModel()->proxyRowAt(row);

    openItemEditDialog(m_formProxyEdit, ctrl(), proxyRow);
}

void ProxiesWindow::deleteItem(int row)
{
    const auto &proxyRow = proxyListModel()->proxyRowAt(row);
    if (proxyRow.isNull())
        return;

    ctrl()->deleteProxy(proxyRow.proxyId);
}

void ProxiesWindow::retranslateUi()
{
    ListWindow::retranslateUi();

    updateRelayStatus();
}

void ProxiesWindow::retranslateWindowTitle()
{
    this->setWindowTitle(tr("Proxies"));
}

void ProxiesWindow::setupHeader()
{
    // Relay Status
    setupRelayStatus();

    auto layout = headerLayout();
    layout->insertWidget(1, m_iconRelayError);
    layout->insertWidget(2, m_labelRelayStatus);
}

void ProxiesWindow::setupRelayStatus()
{
    m_iconRelayError = ControlUtil::createIconLabel(":/icons/error.png", QSize(16, 16));
    m_iconRelayError->setVisible(false);

    m_labelRelayStatus = ControlUtil::createLabel();
    m_labelRelayStatus->setObjectName("labelRelayStatus");

    auto proxyManager = Fort::proxyManager();
    if (!proxyManager) {
        m_labelRelayStatus->setVisible(false); // no Proxy relay on Windows 7
        return;
    }

    connect(proxyManager, &ProxyManager::statusChanged, this, &ProxiesWindow::updateRelayStatus);
}

void ProxiesWindow::setupTableProxiesHeader()
{
    auto header = listView()->horizontalHeader();

    header->setSectionResizeMode(int(ProxyListColumn::Name), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ProxyListColumn::Type), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ProxyListColumn::Address), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ProxyListColumn::State), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ProxyListColumn::ModTime), QHeaderView::Interactive);
    header->setStretchLastSection(true);

    header->resizeSection(int(ProxyListColumn::Name), 250);
    header->resizeSection(int(ProxyListColumn::Type), 70);
    header->resizeSection(int(ProxyListColumn::Address), 200);
    header->resizeSection(int(ProxyListColumn::State), 200);
    header->resizeSection(int(ProxyListColumn::ModTime), 130);
}

void ProxiesWindow::updateRelayStatus()
{
    auto proxyManager = Fort::proxyManager();
    if (!proxyManager)
        return;

    const ProxyRelayStatus &status = proxyManager->status();

    m_labelRelayStatus->setText(relayStatusText(status));
    m_labelRelayStatus->setToolTip(status.errorMessage);

    m_iconRelayError->setToolTip(status.errorMessage);
    m_iconRelayError->setVisible(!status.errorMessage.isEmpty());
}

QString ProxiesWindow::relayStatusText(const ProxyRelayStatus &status)
{
    switch (status.state()) {
    case ProxyRelayStatus::StateStopped:
        return tr("Relay is stopped");
    case ProxyRelayStatus::StateRunning:
        return tr("Relay is running");
    case ProxyRelayStatus::StateRunningWithErrors:
        return tr("Relay is running with errors. Not listening: %1").arg(status.offListenersText());
    default:
        return tr("Relay error");
    }
}
