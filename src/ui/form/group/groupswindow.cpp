#include "groupswindow.h"

#include <QHeaderView>

#include <conf/confgroupmanager.h>
#include <conf/confmanager.h>
#include <form/controls/controlutil.h>
#include <form/controls/tableview.h>
#include <form/dialog/dialogutil.h>
#include <fortglobal.h>
#include <model/grouplistmodel.h>
#include <user/iniuser.h>
#include <util/conf/confutil.h>

#include "groupeditdialog.h"
#include "groupscontroller.h"

using namespace Fort;

namespace {

inline constexpr int GROUPS_HEADER_VERSION = 1;

}

GroupsWindow::GroupsWindow(QWidget *parent) :
    ListWindow(new GroupsController(), groupListModel(), parent)
{
    setupTableGroupsHeader();

    initialize();

    setupFormWindow(iniUser());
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
    auto &iniUser = Fort::iniUser();

    saveIniWindowGeometry();

    auto header = listView()->horizontalHeader();
    iniUser.setGroupsHeader(header->saveState());
    iniUser.setGroupsHeaderVersion(GROUPS_HEADER_VERSION);

    confManager()->saveIniUser();
}

void GroupsWindow::restoreWindowState()
{
    const auto &iniUser = Fort::iniUser();

    restoreIniWindowGeometry(QSize(500, 600));

    if (iniUser.groupsHeaderVersion() == GROUPS_HEADER_VERSION) {
        auto header = listView()->horizontalHeader();
        header->restoreState(iniUser.groupsHeader());
    }
}

GroupEditDialog *GroupsWindow::showGroupEditDialog(int groupId, QWidget *parent)
{
    auto ctrl = new GroupsController();

    auto w = new GroupEditDialog(ctrl, parent);
    ControlUtil::deleteOnClose(w);

    ctrl->setParent(w);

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
