#include "listwindow.h"

#include <QHeaderView>
#include <QMenu>
#include <QPushButton>
#include <QVBoxLayout>

#include <conf/confmanager.h>
#include <form/basecontroller.h>
#include <form/controls/controlutil.h>
#include <form/controls/headerbuttons.h>
#include <form/controls/menuutil.h>
#include <form/controls/tableview.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>
#include <user/iniuser.h>
#include <util/iconcache.h>
#include <util/model/tableitemmodel.h>

using namespace Fort;

ListWindow::ListWindow(BaseController *ctrl, TableItemModel *listModel, QWidget *parent) :
    FormWindow(parent), m_ctrl(ctrl), m_listModel(listModel)
{
    ctrl->setParent(this);

    setupUi();
    setupController();
}

int ListWindow::listCurrentIndex() const
{
    return m_listView->currentRow();
}

void ListWindow::initialize()
{
    // Actions on list view's current changed
    setupListViewChanged();

    // Actions on list model's changed
    setupListModelChanged();

    emit ctrl()->retranslateUi();
}

void ListWindow::saveListWindowState(const QString &headerName, int headerVersion)
{
    auto &iniUser = Fort::iniUser();

    saveIniWindowGeometry();

    auto header = listView()->horizontalHeader();
    iniUser.setWindowHeader(iniGroup(), headerName, header->saveState());
    iniUser.setWindowHeaderVersion(iniGroup(), headerName, headerVersion);

    confManager()->saveIniUser();
}

void ListWindow::restoreListWindowState(
        const QString &headerName, int headerVersion, const QSize &defaultSize)
{
    const auto &iniUser = Fort::iniUser();

    restoreIniWindowGeometry(defaultSize);

    if (iniUser.windowHeaderVersion(iniGroup(), headerName) == headerVersion) {
        auto header = listView()->horizontalHeader();
        header->restoreState(iniUser.windowHeader(iniGroup(), headerName));
    }
}

void ListWindow::setupController()
{
    connect(ctrl(), &BaseController::retranslateUi, this, &ListWindow::retranslateUi);
}

void ListWindow::retranslateUi()
{
    this->unsetLocale();

    m_btEdit->setText(tr("Edit"));
    m_actAdd->setText(tr("Add"));
    m_actEdit->setText(tr("Edit"));
    m_actRemove->setText(tr("Remove"));

    listModel()->refreshTexts();

    retranslateWindowTitle();
}

void ListWindow::setupUi()
{
    // Header
    auto header = setupHeader();

    // Table
    setupListView();

    auto layout = ControlUtil::createVLayout(/*margin=*/6);
    layout->addWidget(createHeaderWidget(header));
    layout->addWidget(m_listView, 1);

    this->setLayout(layout);

    // Font
    this->setFont(WindowManager::defaultFont());

    // Size
    this->setMinimumSize(500, 300);
}

QLayout *ListWindow::setupHeader()
{
    // Edit Menu
    auto editMenu = MenuUtil::createMenu(this);

    m_actAdd = editMenu->addAction(IconCache::icon(":/icons/add.png"), QString());
    m_actAdd->setObjectName("actAdd");
    m_actAdd->setShortcut(QKeyCombination(Qt::CTRL, Qt::Key_N));

    m_actEdit = editMenu->addAction(IconCache::icon(":/icons/pencil.png"), QString());
    m_actEdit->setObjectName("actEdit");
    m_actEdit->setShortcut(Qt::Key_Enter);

    m_actRemove = editMenu->addAction(IconCache::icon(":/icons/delete.png"), QString());
    m_actRemove->setObjectName("actRemove");
    m_actRemove->setShortcut(Qt::Key_Delete);

    connect(m_actAdd, &QAction::triggered, this, &ListWindow::addNewItem);
    connect(m_actEdit, &QAction::triggered, this, &ListWindow::editSelectedItem);
    connect(m_actRemove, &QAction::triggered, this, [&] {
        windowManager()->showConfirmBox(this, [&] { deleteSelectedItem(); }, removeConfirmText());
    });

    m_btEdit = ControlUtil::createButton(":/icons/pencil.png");
    m_btEdit->setObjectName("btEdit");
    m_btEdit->setMenu(editMenu);

    // Header buttons
    auto headerButtons = new HeaderButtons();

    m_headerLayout =
            ControlUtil::createHLayoutByWidgets({ m_btEdit, /*stretch*/ nullptr, headerButtons });

    return m_headerLayout;
}

void ListWindow::setupListView()
{
    m_listView = new TableView();
    m_listView->setObjectName("listView");
    m_listView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_listView->setSelectionBehavior(QAbstractItemView::SelectRows);

    m_listView->setModel(listModel());

    m_listView->setMenu(m_btEdit->menu());

    connect(m_listView, &TableView::activated, m_actEdit, &QAction::trigger);
}

void ListWindow::setupListViewChanged()
{
    const auto refreshListViewChanged = [&] {
        const int listIndex = listCurrentIndex();
        const bool itemSelected = (listIndex >= 0);
        m_actEdit->setEnabled(itemSelected);
        m_actRemove->setEnabled(itemSelected && isItemRemovable(listIndex));
    };

    refreshListViewChanged();

    connect(m_listView, &TableView::currentIndexChanged, this, refreshListViewChanged);
}

void ListWindow::setupListModelChanged()
{
    const auto refreshAdd = [&] { m_actAdd->setEnabled(listModel()->rowCount() < listMaxCount()); };

    refreshAdd();

    connect(listModel(), &TableItemModel::modelReset, this, refreshAdd);
    connect(listModel(), &TableItemModel::rowsRemoved, this, refreshAdd);
}

void ListWindow::editSelectedItem()
{
    const int listIndex = listCurrentIndex();
    if (listIndex < 0)
        return;

    editItem(listIndex);
}

void ListWindow::deleteSelectedItem()
{
    deleteItem(listCurrentIndex());
}
