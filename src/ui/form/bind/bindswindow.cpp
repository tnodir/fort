#include "bindswindow.h"

#include <QHeaderView>

#include <form/controls/tableview.h>
#include <fortglobal.h>
#include <model/bindlistmodel.h>
#include <user/iniuser.h>
#include <util/conf/confutil.h>

#include "bindeditdialog.h"
#include "bindscontroller.h"

using namespace Fort;

namespace {

inline constexpr int BINDS_HEADER_VERSION = 1;

}

BindsWindow::BindsWindow(QWidget *parent) :
    ListWindow(new BindsController(), bindListModel(), parent)
{
    setupTableBindsHeader();

    initialize();

    setupFormWindow(iniUser());
}

QString BindsWindow::iniGroup() const
{
    return IniUser::bindWindowGroup();
}

BindsController *BindsWindow::ctrl() const
{
    return static_cast<BindsController *>(ListWindow::ctrl());
}

void BindsWindow::saveWindowState(bool /*wasVisible*/)
{
    saveListWindowState("bindsHeader", BINDS_HEADER_VERSION);
}

void BindsWindow::restoreWindowState()
{
    restoreListWindowState("bindsHeader", BINDS_HEADER_VERSION, QSize(800, 500));
}

int BindsWindow::listMaxCount() const
{
    return ConfUtil::bindMaxCount();
}

QString BindsWindow::removeConfirmText() const
{
    return tr("Are you sure to remove selected interface?") + "\n\n"
            + tr("Its programs won't be bound: they'll connect by any interface.");
}

void BindsWindow::addNewItem()
{
    openItemEditDialog(m_formBindEdit, ctrl(), BindRow());
}

void BindsWindow::editItem(int row)
{
    const auto &bindRow = bindListModel()->bindRowAt(row);

    openItemEditDialog(m_formBindEdit, ctrl(), bindRow);
}

void BindsWindow::deleteItem(int row)
{
    const auto &bindRow = bindListModel()->bindRowAt(row);
    if (bindRow.isNull())
        return;

    ctrl()->deleteBind(bindRow.bindId);
}

void BindsWindow::retranslateWindowTitle()
{
    this->setWindowTitle(tr("Interfaces"));
}

void BindsWindow::setupTableBindsHeader()
{
    auto header = listView()->horizontalHeader();

    header->setSectionResizeMode(int(BindListColumn::Name), QHeaderView::Interactive);
    header->setSectionResizeMode(int(BindListColumn::Adapter), QHeaderView::Interactive);
    header->setSectionResizeMode(int(BindListColumn::Address), QHeaderView::Interactive);
    header->setSectionResizeMode(int(BindListColumn::ModTime), QHeaderView::Interactive);
    header->setStretchLastSection(true);

    header->resizeSection(int(BindListColumn::Name), 200);
    header->resizeSection(int(BindListColumn::Adapter), 180);
    header->resizeSection(int(BindListColumn::Address), 250);
    header->resizeSection(int(BindListColumn::ModTime), 130);
}
