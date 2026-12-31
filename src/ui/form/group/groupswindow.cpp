#include "groupswindow.h"

#include <QHeaderView>

#include <conf/confgroupmanager.h>
#include <form/controls/tableview.h>
#include <form/dialog/dialogutil.h>
#include <fortglobal.h>
#include <model/grouplistmodel.h>
#include <user/iniuser.h>
#include <util/conf/confutil.h>

#include "groupeditdialog.h"
#include "groupscontroller.h"

using namespace Fort;

GroupsWindow::GroupsWindow(QWidget *parent) :
    ListWindow(new GroupsController(), groupListModel(), parent)
{
    setupTableGroupsHeader();

    initialize();

    setupFormWindow();
}

QString GroupsWindow::iniGroup() const
{
    return IniUser::groupWindowGroup();
}

GroupsController *GroupsWindow::ctrl() const
{
    return static_cast<GroupsController *>(ListWindow::ctrl());
}

void GroupsWindow::saveWindowState(bool /*wasVisible*/)
{
    saveListWindowState("groupsHeader");
}

void GroupsWindow::restoreWindowState()
{
    restoreListWindowState("groupsHeader", QSize(500, 600));
}

GroupEditDialog *GroupsWindow::showGroupEditDialog(int groupId, QWidget *parent)
{
    auto w = DialogUtil::createEditDialog<GroupEditDialog, GroupsController>(parent);

    // Initialize the Group edit dialog
    {
        Group group;
        confGroupManager()->loadGroupById(group, groupId);
        w->initialize(group);
    }

    DialogUtil::showDialog(w);

    return w;
}

int GroupsWindow::listMaxCount() const
{
    return ConfUtil::groupMaxCount();
}

QString GroupsWindow::removeConfirmText() const
{
    return tr("Are you sure to remove selected group?");
}

void GroupsWindow::addNewItem()
{
    openGroupEditForm({});
}

void GroupsWindow::editItem(int row)
{
    const auto &groupRow = groupListModel()->groupRowAt(row);

    openGroupEditForm(groupRow);
}

void GroupsWindow::deleteItem(int row)
{
    const auto &groupRow = groupListModel()->groupRowAt(row);
    if (groupRow.isNull())
        return;

    ctrl()->deleteGroup(groupRow.groupId);
}

void GroupsWindow::retranslateWindowTitle()
{
    this->setWindowTitle(tr("Groups"));
}

void GroupsWindow::setupTableGroupsHeader()
{
    auto header = listView()->horizontalHeader();

    header->setSectionResizeMode(0, QHeaderView::Interactive);
    header->setSectionResizeMode(1, QHeaderView::Interactive);
    header->setStretchLastSection(true);

    header->resizeSection(0, 360);
    header->resizeSection(1, 130);
}

void GroupsWindow::openGroupEditForm(const GroupRow &groupRow)
{
    if (!m_formGroupEdit) {
        m_formGroupEdit = new GroupEditDialog(ctrl(), this);
    }

    m_formGroupEdit->initialize(groupRow);

    WidgetWindow::showWidget(m_formGroupEdit);
}
