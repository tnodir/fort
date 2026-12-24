#include "connbasewindow.h"

#include <QAction>
#include <QMenu>
#include <QPushButton>

#include <appinfo/appinfocache.h>
#include <conf/app.h>
#include <conf/confappmanager.h>
#include <form/controls/appinforow.h>
#include <form/controls/controlutil.h>
#include <form/controls/menuutil.h>
#include <form/controls/searchfield.h>
#include <form/controls/tableview.h>
#include <form/prog/programeditdialog.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <model/connlistmodel.h>
#include <util/guiutil.h>
#include <util/iconcache.h>
#include <util/net/netformatutil.h>
#include <util/osutil.h>

using namespace Fort;

ConnBaseWindow::ConnBaseWindow(QWidget *parent, Qt::WindowFlags f) : FormWindow(parent, f) { }

void ConnBaseWindow::setupEditMenu()
{
    auto menu = MenuUtil::createMenu(this);

    setupProgramActions(menu);
    setupFilterActions(menu);

    menu->addSeparator();

    setupConnActions(menu);
    setupRemoveActions(menu);

    m_actClearAll = menu->addAction(IconCache::icon(":/icons/broom.png"), QString());
    m_actClearAll->setObjectName("actClearAll");

    menu->addSeparator();

    m_actFind = menu->addAction(IconCache::icon(":/icons/magnifier.png"), QString());
    m_actFind->setObjectName("actFind");
    m_actFind->setShortcut(QKeySequence::Find);

    m_btEdit = ControlUtil::createButton(":/icons/pencil.png");
    m_btEdit->setObjectName("btEdit");
    m_btEdit->setMenu(menu);
}

void ConnBaseWindow::setupProgramActions(QMenu *menu)
{
    m_actAddFilter = menu->addAction(IconCache::icon(":/icons/filter_add.png"), QString());
    m_actAddFilter->setObjectName("actAddFilter");
    m_actAddFilter->setShortcut(Qt::ControlModifier | Qt::ShiftModifier | Qt::Key_N);

    m_actAddProgram = menu->addAction(IconCache::icon(":/icons/application.png"), QString());
    m_actAddProgram->setObjectName("actAddProgram");
    m_actAddProgram->setShortcut(QKeyCombination(Qt::CTRL, Qt::Key_N));

    m_actFilterApp = menu->addAction(IconCache::icon(":/icons/table_tab_search.png"), QString());
    m_actFilterApp->setObjectName("actFilterApp");
}

void ConnBaseWindow::setupConnActions(QMenu *menu)
{
    m_actCopyAsFilter = menu->addAction(IconCache::icon(":/icons/script.png"), QString());
    m_actCopyAsFilter->setObjectName("actCopyAsFilter");
    m_actCopyAsFilter->setShortcut(Qt::ControlModifier | Qt::ShiftModifier | Qt::Key_C);

    m_actCopy = menu->addAction(IconCache::icon(":/icons/page_copy.png"), QString());
    m_actCopy->setObjectName("actCopy");
    m_actCopy->setShortcut(Qt::Key_Copy);

    m_actLookupIp = menu->addAction(IconCache::icon(":/icons/magnifier.png"), QString());
    m_actLookupIp->setObjectName("actLookupIp");
    m_actLookupIp->setShortcut(Qt::ControlModifier | Qt::ShiftModifier | Qt::Key_L);

    m_actFilterSim = menu->addAction(IconCache::icon(":/icons/filter.png"), QString());
    m_actFilterSim->setObjectName("actFilterSim");
}

void ConnBaseWindow::setupEditSearch(const std::function<void(const QString &text)> &onChanged)
{
    m_editSearch = ControlUtil::createSearchEdit(onChanged);
}

void ConnBaseWindow::setupEditConnections()
{
    setupConnRowAction(m_actAddFilter, [&](const ConnRow &connRow) { addConnFilter(connRow); });
    setupConnRowAction(m_actAddProgram, [&](const ConnRow &connRow) {
        windowManager()->openProgramEditForm(connRow.appPath, connRow.confAppId, this);
    });
    setupConnRowAction(m_actFilterApp, [&](const ConnRow &connRow) { filterConnApp(connRow); });
    connect(m_actCopyAsFilter, &QAction::triggered, this,
            [&] { GuiUtil::setClipboardData(selectedRowsAsFilter()); });
    connect(m_actCopy, &QAction::triggered, this, [&] { currentConnView()->copySelectedText(); });
    setupConnRowAction(m_actLookupIp, [&](const ConnRow &connRow) {
        OsUtil::openIpLocationUrl(NetFormatUtil::ipToText(connRow.remoteIp, connRow.isIPv6));
    });
    setupConnRowAction(m_actFilterSim,
            [&](const ConnRow &connRow) { windowManager()->showFilterSimWindowConn(connRow); });
    ControlUtil::setupFindAction(m_actFind, m_editSearch);
}

void ConnBaseWindow::setupConnRowAction(
        QAction *action, const std::function<void(const ConnRow &connRow)> &func)
{
    connect(action, &QAction::triggered, this, [this, func] {
        // The model's row cache may change by the action
        const ConnRow connRow = currentConnRow();

        if (!connRow.isNull()) {
            func(connRow);
        }
    });
}

TableView *ConnBaseWindow::createConnView(QAbstractItemModel *model, const QString &objectName)
{
    auto view = new TableView();
    view->setObjectName(objectName);
    view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);

    view->setModel(model);
    view->keepSelectionByIds();

    view->setMenu(m_btEdit->menu());

    return view;
}

void ConnBaseWindow::setupAppInfoRow(const QList<TableView *> &views)
{
    m_appInfoRow = new AppInfoRow([&] {
        const auto &connRow = currentConnRow();
        return connRow.isNull() ? QString() : connRow.appPath;
    });
    m_appInfoRow->setObjectName("appInfoRow");

    for (const auto view : views) {
        connect(view, &TableView::currentIndexChanged, m_appInfoRow, &AppInfoRow::refresh);
    }
}

void ConnBaseWindow::retranslateEditMenu()
{
    m_btEdit->setText(tr("Edit"));
    m_actAddFilter->setText(tr("Add Filter"));
    m_actAddProgram->setText(tr("Add Program"));
    m_actFilterApp->setText(tr("Filter by Program"));
    m_actCopyAsFilter->setText(tr("Copy as Filter"));
    m_actCopy->setText(tr("Copy"));
    m_actLookupIp->setText(tr("Lookup IP"));
    m_actFilterSim->setText(tr("Filter Simulator"));
    m_actClearAll->setText(tr("Clear All"));
    m_actFind->setText(tr("Find"));
}

void ConnBaseWindow::setRowActionsEnabled(bool rowSelected, bool appSelected)
{
    m_actAddFilter->setEnabled(rowSelected);
    m_actAddProgram->setEnabled(appSelected);
    m_actFilterApp->setEnabled(appSelected);
    m_actCopyAsFilter->setEnabled(rowSelected);
    m_actCopy->setEnabled(rowSelected);
    m_actLookupIp->setEnabled(rowSelected);
    m_actFilterSim->setEnabled(rowSelected);
    m_appInfoRow->setVisible(appSelected);
}

void ConnBaseWindow::setConnActionsVisible(bool visible)
{
    // A hidden action's shortcut doesn't work
    for (auto action : { m_actAddFilter, m_actCopyAsFilter, m_actLookupIp, m_actFilterSim }) {
        action->setVisible(visible);
    }
}

void ConnBaseWindow::filterConnApp(const ConnRow &connRow)
{
    const App app = confAppManager()->appByIdOrPath(connRow.confAppId, connRow.appPath);

    const QString appName =
            app.appName.isEmpty() ? appInfoCache()->appName(connRow.appPath) : app.appName;

    setAppFilter(app, appName);
}

void ConnBaseWindow::addConnFilter(const ConnRow &connRow)
{
    auto form = windowManager()->openProgramEditForm(connRow.appPath, connRow.confAppId, this);

    form->addConnFilter(connRow);
}
