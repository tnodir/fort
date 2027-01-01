#include "groupsselector.h"

#include <conf/confgroupmanager.h>
#include <form/controls/pushbutton.h>
#include <fortglobal.h>
#include <model/grouplistmodel.h>
#include <util/conf/confutil.h>

using namespace Fort;

GroupsSelector::GroupsSelector(QWidget *parent) :
    MaskSelector(Fort::groupListModel(), WindowGroups, ":/icons/application_double.png", parent)
{
    setMaxCount(ConfUtil::groupMaxCount());

    connect(Fort::confGroupManager(), &ConfGroupManager::groupRemoved, this,
            &GroupsSelector::onIdRemoved);
}

void GroupsSelector::setupFilter()
{
    menuButton()->setFlat(true);
    setupIconButton();
    setIsTristate(true);
    enableZeroItem();
    addClearButton();
}

void GroupsSelector::resetFilter()
{
    setMask(0);
    setUncheckedMask(0);
}

void GroupsSelector::retranslateUi()
{
    MaskSelector::retranslateUi();

    menuButton()->setToolTip(
            tr("Select Groups.\n"
               "A program is enabled only if ANY of its exclusive groups is enabled,\n"
               "or, without exclusive groups, ANY of its groups is enabled."));
}

QString GroupsSelector::groupText(const GroupRow &groupRow, const QString &text)
{
    return groupRow.exclusive ? text + ' ' + tr("(exclusive)") : text;
}

QString GroupsSelector::titleText() const
{
    return tr("Groups");
}

QString GroupsSelector::zeroItemText() const
{
    return tr("No Group");
}

MaskSelectorItem GroupsSelector::itemAt(int row) const
{
    const auto &groupRow = Fort::groupListModel()->groupRowAt(row);

    return { groupRow.groupId, groupText(groupRow, groupRow.groupName) };
}
