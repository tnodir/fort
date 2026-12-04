#include "proxieswindow.h"

#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QVBoxLayout>

#include <conf/confmanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/headerbuttons.h>
#include <form/controls/tableview.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/proxylistmodel.h>
#include <proxy/proxymanager.h>
#include <user/iniuser.h>
#include <util/conf/confutil.h>
#include <util/iconcache.h>

#include "proxiescontroller.h"
#include "proxyeditdialog.h"

using namespace Fort;

namespace {

inline constexpr int PROXIES_HEADER_VERSION = 1;

}

ProxiesWindow::ProxiesWindow(QWidget *parent) :
    FormWindow(parent), m_ctrl(new ProxiesController(this))
{
    setupUi();
    setupController();

    setupFormWindow(iniUser());
}

QString ProxiesWindow::iniGroup() const
{
    return IniUser::proxyWindowGroup();
}

void ProxiesWindow::saveWindowState(bool /*wasVisible*/)
{
    auto &iniUser = Fort::iniUser();

    saveIniWindowGeometry();

    auto header = m_proxyListView->horizontalHeader();
    iniUser.setProxiesHeader(header->saveState());
    iniUser.setProxiesHeaderVersion(PROXIES_HEADER_VERSION);

    confManager()->saveIniUser();
}

void ProxiesWindow::restoreWindowState()
{
    const auto &iniUser = Fort::iniUser();

    restoreIniWindowGeometry(QSize(700, 600));

    if (iniUser.proxiesHeaderVersion() == PROXIES_HEADER_VERSION) {
        auto header = m_proxyListView->horizontalHeader();
        header->restoreState(iniUser.proxiesHeader());
    }
}

void ProxiesWindow::setupController()
{
    connect(ctrl(), &ProxiesController::retranslateUi, this, &ProxiesWindow::retranslateUi);

    emit ctrl()->retranslateUi();
}

void ProxiesWindow::retranslateUi()
{
    this->unsetLocale();

    m_btEdit->setText(tr("Edit"));
    m_actAddProxy->setText(tr("Add"));
    m_actEditProxy->setText(tr("Edit"));
    m_actRemoveProxy->setText(tr("Remove"));

    updateRelayStatus();

    proxyListModel()->refreshTexts();

    this->setWindowTitle(tr("Proxies"));
}

void ProxiesWindow::setupUi()
{
    // Header
    auto header = setupHeader();

    // Table
    setupTableProxies();
    setupTableProxiesHeader();

    // Actions on proxies table's current changed
    setupTableProxiesChanged();

    // Actions on proxy list model's changed
    setupProxyListModelChanged();

    auto layout = ControlUtil::createVLayout(/*margin=*/6);
    layout->addWidget(createHeaderWidget(header));
    layout->addWidget(m_proxyListView, 1);

    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Size
    this->setMinimumSize(500, 300);
}

QLayout *ProxiesWindow::setupHeader()
{
    // Edit Menu
    auto editMenu = ControlUtil::createMenu(this);

    m_actAddProxy = editMenu->addAction(IconCache::icon(":/icons/add.png"), QString());
    m_actAddProxy->setObjectName("actAddProxy");
    m_actAddProxy->setShortcut(QKeyCombination(Qt::CTRL, Qt::Key_N));

    m_actEditProxy = editMenu->addAction(IconCache::icon(":/icons/pencil.png"), QString());
    m_actEditProxy->setObjectName("actEditProxy");
    m_actEditProxy->setShortcut(Qt::Key_Enter);

    m_actRemoveProxy = editMenu->addAction(IconCache::icon(":/icons/delete.png"), QString());
    m_actRemoveProxy->setObjectName("actRemoveProxy");
    m_actRemoveProxy->setShortcut(Qt::Key_Delete);

    connect(m_actAddProxy, &QAction::triggered, this, &ProxiesWindow::addNewProxy);
    connect(m_actEditProxy, &QAction::triggered, this, &ProxiesWindow::editSelectedProxy);
    connect(m_actRemoveProxy, &QAction::triggered, this, [&] {
        windowManager()->showConfirmBox(
                this, [&] { deleteSelectedProxy(); }, tr("Are you sure to remove selected proxy?"));
    });

    m_btEdit = ControlUtil::createButton(":/icons/pencil.png");
    m_btEdit->setObjectName("btEdit");
    m_btEdit->setMenu(editMenu);

    // Relay Status
    setupRelayStatus();

    // Header buttons
    m_headerButtons = new HeaderButtons();

    auto layout = ControlUtil::createHLayoutByWidgets({ m_btEdit, m_iconRelayError,
            m_labelRelayStatus, /*stretch*/ nullptr, m_headerButtons });

    return layout;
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

void ProxiesWindow::setupTableProxies()
{
    m_proxyListView = new TableView();
    m_proxyListView->setObjectName("proxyListView");
    m_proxyListView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_proxyListView->setSelectionBehavior(QAbstractItemView::SelectRows);

    m_proxyListView->setModel(proxyListModel());

    m_proxyListView->setMenu(m_btEdit->menu());

    connect(m_proxyListView, &TableView::activated, m_actEditProxy, &QAction::trigger);
}

void ProxiesWindow::setupTableProxiesHeader()
{
    auto header = m_proxyListView->horizontalHeader();

    header->setSectionResizeMode(int(ProxyListColumn::Name), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ProxyListColumn::Type), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ProxyListColumn::Address), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ProxyListColumn::ModTime), QHeaderView::Interactive);
    header->setStretchLastSection(true);

    header->resizeSection(int(ProxyListColumn::Name), 250);
    header->resizeSection(int(ProxyListColumn::Type), 70);
    header->resizeSection(int(ProxyListColumn::Address), 200);
    header->resizeSection(int(ProxyListColumn::ModTime), 130);
}

void ProxiesWindow::setupTableProxiesChanged()
{
    const auto refreshTableProxiesChanged = [&] {
        const int proxyIndex = proxyListCurrentIndex();
        const bool proxySelected = (proxyIndex >= 0);
        m_actEditProxy->setEnabled(proxySelected);
        m_actRemoveProxy->setEnabled(proxySelected);
    };

    refreshTableProxiesChanged();

    connect(m_proxyListView, &TableView::currentIndexChanged, this, refreshTableProxiesChanged);
}

void ProxiesWindow::setupProxyListModelChanged()
{
    const auto refreshAddProxy = [&] {
        m_actAddProxy->setEnabled(proxyListModel()->rowCount() < ConfUtil::proxyMaxCount());
    };

    refreshAddProxy();

    connect(proxyListModel(), &ProxyListModel::modelReset, this, refreshAddProxy);
    connect(proxyListModel(), &ProxyListModel::rowsRemoved, this, refreshAddProxy);
}

void ProxiesWindow::addNewProxy()
{
    openProxyEditForm({});
}

void ProxiesWindow::editSelectedProxy()
{
    const int proxyIndex = proxyListCurrentIndex();
    if (proxyIndex < 0)
        return;

    const auto &proxyRow = proxyListModel()->proxyRowAt(proxyIndex);

    openProxyEditForm(proxyRow);
}

void ProxiesWindow::openProxyEditForm(const ProxyRow &proxyRow)
{
    if (!m_formProxyEdit) {
        m_formProxyEdit = new ProxyEditDialog(ctrl(), this);
    }

    m_formProxyEdit->initialize(proxyRow);

    WidgetWindow::showWidget(m_formProxyEdit);
}

void ProxiesWindow::deleteProxy(int row)
{
    const auto &proxyRow = proxyListModel()->proxyRowAt(row);
    if (proxyRow.isNull())
        return;

    ctrl()->deleteProxy(proxyRow.proxyId);
}

void ProxiesWindow::deleteSelectedProxy()
{
    deleteProxy(proxyListCurrentIndex());
}

int ProxiesWindow::proxyListCurrentIndex() const
{
    return m_proxyListView->currentRow();
}

void ProxiesWindow::updateRelayStatus()
{
    auto proxyManager = Fort::proxyManager();
    if (!proxyManager)
        return;

    const ProxyRelayStatus &status = proxyManager->status();

    m_labelRelayStatus->setText(relayStatusText(status));
    m_labelRelayStatus->setToolTip(status.errorMessage);

    m_iconRelayError->setVisible(!status.errorMessage.isEmpty());
}

QString ProxiesWindow::relayStatusText(const ProxyRelayStatus &status)
{
    if (status.listening4 && status.listening6) {
        return tr("Relay is running");
    }

    if (status.listening4) {
        return tr("Relay is running for IPv4 only");
    }

    if (status.listening6) {
        return tr("Relay is running for IPv6 only");
    }

    return status.errorMessage.isEmpty() ? tr("Relay is stopped") : tr("Relay error");
}
