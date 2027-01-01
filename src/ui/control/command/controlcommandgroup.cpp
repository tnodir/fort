#include "controlcommandgroup.h"

#include <conf/confgroupmanager.h>
#include <conf/confrulemanager.h>
#include <conf/group.h>
#include <fortglobal.h>

#include "controlcommandutil.h"
#include "controlobjectutil.h"

using namespace Fort;

namespace {

enum GroupAction : qint8 {
    GroupActionInvalid = -1,
    GroupActionOn = 0,
    GroupActionOff,
    GroupActionAdd,
    GroupActionDel,
    GroupActionSet,
    GroupActionList,
};

QStringList groupActionNames()
{
    // Sync with enum GroupAction
    return { "on", "off", "add", "del", "set", "list" };
}

GroupAction groupActionByText(const QString &commandText, bool &report)
{
    report = (commandText == "report");

    return GroupAction(groupActionNames().indexOf(commandText));
}

int groupActionArgsCount(GroupAction groupAction)
{
    switch (groupAction) {
    case GroupActionSet:
        return 3; // with the fields' arguments
    case GroupActionList:
        return 1;
    default:
        return 2;
    }
}

bool reportCommandGroupAction(ProcessCommandResult &r, const Group &group)
{
    const auto groupAction = group.enabled ? GroupActionOn : GroupActionOff;

    return ControlCommandUtil::setReportResult(
            r, groupAction, groupActionNames().value(groupAction));
}

QVariantMap groupFields(const Group &group)
{
    return {
        { "enabled", group.enabled },
        { "exclusive", group.exclusive },
        { "periodEnabled", group.periodEnabled },
        { "period", QVariant::fromValue(group.periodId) },
        { "rule", confRuleManager()->ruleNameById(group.ruleId) },
        { "name", group.groupName },
        { "notes", group.notes },
    };
}

void fillGroupOptions(Group &group, const QVariantMap &fields)
{
    group.enabled = fields["enabled"].toBool();
    group.exclusive = fields["exclusive"].toBool();
    group.periodEnabled = fields["periodEnabled"].toBool();
    group.periodId = fields["period"].toUInt();
    group.notes = fields["notes"].toString();
}

bool fillGroupName(ProcessCommandResult &r, Group &group, const QString &groupName)
{
    if (groupName.isEmpty()) {
        return ControlCommandUtil::setErrorResult(r, Control::ErrorInvalidArgument,
                ControlCommandUtil::invalidValueText("name", groupName));
    }

    group.groupName = groupName;

    return true;
}

bool setGroupFields(ProcessCommandResult &r, Group &group, const QVariantList &args, int index)
{
    QVariantMap fields = groupFields(group);

    if (!ControlCommandUtil::parseFieldArgs(args, index, fields, r))
        return false;

    if (!fillGroupName(r, group, fields["name"].toString()))
        return false;

    if (!ControlCommandUtil::findRuleIdByName(fields["rule"].toString(), group.ruleId, r))
        return false;

    fillGroupOptions(group, fields);

    return ControlCommandUtil::checkActionResult(
            r, confGroupManager()->addOrUpdateGroup(group), "Cannot save the Group");
}

bool addGroup(ProcessCommandResult &r, const QVariantList &args)
{
    Group group;
    group.groupName = args.value(1).toString();

    if (!setGroupFields(r, group, args, 2))
        return false;

    return ControlCommandUtil::setIdResult(r, group.groupId);
}

QVariantMap groupObject(const Group &group)
{
    QVariantMap fields = groupFields(group);
    fields.insert("id", QVariant::fromValue(group.groupId));

    return fields;
}

bool listGroups(ProcessCommandResult &r)
{
    return ControlCommandUtil::listObjects(
            r, [](const auto &func) { return confGroupManager()->walkGroups(func); }, groupObject);
}

bool loadGroupByArg(ProcessCommandResult &r, Group &group, const QVariantList &args)
{
    return ControlObjectUtil::loadObject(
            ControlObjectUtil::ObjectGroup, args.value(1).toString(),
            [&](int id) { return confGroupManager()->loadGroupById(group, id); }, r);
}

bool processCommandGroupAction(
        ProcessCommandResult &r, const QVariantList &args, GroupAction groupAction, bool report)
{
    if (groupAction == GroupActionList) {
        return listGroups(r);
    }

    if (groupAction == GroupActionAdd) {
        return addGroup(r, args);
    }

    auto confGroupManager = Fort::confGroupManager();

    Group group;

    if (!loadGroupByArg(r, group, args)) {
        return ControlCommandUtil::isNotFoundResult(r);
    }

    if (report) {
        return reportCommandGroupAction(r, group);
    }

    switch (groupAction) {
    case GroupActionDel: {
        return ControlCommandUtil::checkActionResult(
                r, confGroupManager->deleteGroup(group.groupId), "Cannot delete the Group");
    }
    case GroupActionSet: {
        return setGroupFields(r, group, args, 2);
    }
    default: // On or Off
        return ControlCommandUtil::checkActionResult(r,
                confGroupManager->updateGroupEnabled(group.groupId, groupAction == GroupActionOn),
                "Cannot switch the Group");
    }
}

}

ControlCommandHelp ControlCommandGroup::help() const
{
    return {
        .summary = "Manage the Groups of programs",
        .usages = { "group list", "group on|off|report|del <group>",
                "group add <group-name> [<key>=<value>...]", "group set <group> <key>=<value>..." },
        .notes = { "<group>: its id or unique name",
                "<key>: as printed by group list, except id; the period by its id or unique name" },
    };
}

bool ControlCommandGroup::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    bool report = false;
    const GroupAction groupAction = groupActionByText(args.value(0).toString(), report);

    const bool isValidAction = (groupAction != GroupActionInvalid || report);
    if (!isValidAction || args.size() < groupActionArgsCount(groupAction)) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandGroup::processCommand(const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    bool report = false;
    const GroupAction groupAction = groupActionByText(p.args.value(0).toString(), report);

    return processCommandGroupAction(r, p.args, groupAction, report);
}

bool ControlCommandGroup::isReadOnly(const QVariantList &args) const
{
    bool report = false;
    const GroupAction groupAction = groupActionByText(args.value(0).toString(), report);

    return report || groupAction == GroupActionList;
}
