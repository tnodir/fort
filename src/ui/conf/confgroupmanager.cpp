#include "confgroupmanager.h"

#include <QLoggingCategory>

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <conf/group.h>
#include <driver/drivermanager.h>
#include <fortglobal.h>
#include <util/bitutil.h>
#include <util/conf/confbuffer.h>
#include <util/conf/confutil.h>
#include <util/dateutil.h>
#include <util/ioc/ioccontainer.h>

#include "confmanager.h"
#include "conftimeperiodmanager.h"

namespace {

const QLoggingCategory LC("confGroup");

#define SELECT_GROUP_FIELDS                                                                        \
    "    t.group_id,"                                                                              \
    "    t.enabled,"                                                                               \
    "    t.exclusive,"                                                                             \
    "    t.period_enabled,"                                                                        \
    "    t.name,"                                                                                  \
    "    t.notes,"                                                                                 \
    "    t.period_id,"                                                                             \
    "    t.rule_id,"                                                                               \
    "    t.mod_time"

const char *const sqlSelectGroups = "SELECT" SELECT_GROUP_FIELDS "  FROM app_group t"
                                    "  ORDER BY t.group_id;";

const char *const sqlSelectGroupById = "SELECT" SELECT_GROUP_FIELDS "  FROM app_group t"
                                       "  WHERE t.group_id = ?1;";

const char *const sqlInsertGroup = "INSERT INTO app_group(group_id, name, notes, enabled,"
                                   "    exclusive, period_enabled, period_id, rule_id,"
                                   "    mod_time)"
                                   "  VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9);";

const char *const sqlUpdateGroup = "UPDATE app_group"
                                   "  SET name = ?2, notes = ?3, enabled = ?4, exclusive = ?5,"
                                   "    period_enabled = ?6, period_id = ?7, rule_id = ?8,"
                                   "    mod_time = ?9"
                                   "  WHERE group_id = ?1;";

const char *const sqlSelectGroupNameById = "SELECT name FROM app_group WHERE group_id = ?1;";

const char *const sqlSelectGroupIds = "SELECT group_id FROM app_group"
                                      "  WHERE group_id <= ?1 ORDER BY group_id;";

const char *const sqlDeleteGroup = "DELETE FROM app_group WHERE group_id = ?1;";

const char *const sqlDeleteAppGroup = "UPDATE app"
                                      "  SET groups_mask = groups_mask & ~?1"
                                      "  WHERE (groups_mask & ?1) <> 0;";

const char *const sqlUpdateGroupName = "UPDATE app_group SET name = ?2 WHERE group_id = ?1;";

const char *const sqlUpdateGroupEnabled = "UPDATE app_group SET enabled = ?2 WHERE group_id = ?1;";

const char *const sqlSelectEnabledGroupsMask =
        "SELECT COALESCE(SUM(1 << (group_id - 1)), 0) FROM app_group"
        "  WHERE enabled AND group_id BETWEEN 1 AND ?1;";

const char *const sqlUpdateEnabledGroupsMask =
        "UPDATE app_group SET enabled = (?1 >> (group_id - 1)) & 1;";

const char *const sqlUpdateScenariosGroup = "UPDATE scenario"
                                            "  SET groups_on_mask = (groups_on_mask & ~?1) | ?2;";

bool driverWriteGroups(ConfBuffer &confBuf, bool onlyFlags = false)
{
    if (confBuf.hasError()) {
        qCWarning(LC) << "Driver config error:" << confBuf.errorMessage();
        return false;
    }

    auto driverManager = IoC<DriverManager>();
    if (!driverManager->writeGroups(confBuf.buffer(), onlyFlags)) {
        qCWarning(LC) << "Update driver error:" << driverManager->errorMessage();
        return false;
    }

    return true;
}

}

ConfGroupManager::ConfGroupManager(QObject *parent) : ConfManagerBase(parent)
{
    setupGroupNamesCache();
}

void ConfGroupManager::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();
    auto confTimePeriodManager = Fort::dependency<ConfTimePeriodManager>();

    // The imported DB may reuse the ids
    connect(confManager, &ConfManager::imported, this, &ConfGroupManager::clearGroupNamesCache);

    connect(confTimePeriodManager, &ConfTimePeriodManager::activePeriodsChanged, this,
            &ConfGroupManager::updateDriverGroupFlags);
}

QString ConfGroupManager::groupNameById(quint8 groupId)
{
    if (groupId == 0)
        return {};

    QString name = m_groupNamesCache.value(groupId);

    if (name.isEmpty()) {
        name = DbQuery(sqliteDb())
                       .sql(sqlSelectGroupNameById)
                       .vars({ groupId })
                       .execute()
                       .toString();

        m_groupNamesCache.insert(groupId, name);
    }

    return name;
}

QStringList ConfGroupManager::groupNamesByMask(quint32 groupsMask)
{
    QStringList list;

    while (groupsMask != 0) {
        const int groupIndex = BitUtil::bitScanForward(groupsMask);
        if (Q_UNLIKELY(groupIndex == -1))
            break;

        const quint8 groupId = groupIndex + 1;

        list << groupNameById(groupId);

        groupsMask ^= (1u << groupIndex);
    }

    return list;
}

bool ConfGroupManager::addOrUpdateGroup(Group &group)
{
    const bool isNew = (group.groupId == 0);

    if (!saveGroup(group, isNew))
        return false;

    if (isNew) {
        emit groupAdded();
    } else {
        emit groupUpdated();
    }

    updateDriverGroups();

    return true;
}

bool ConfGroupManager::deleteGroup(quint8 groupId)
{
    if (groupId == 0 || groupId > ConfUtil::groupMaxCount())
        return false; // out of range Group

    bool ok = false;

    beginWriteTransaction();

    if (DbQuery(sqliteDb(), &ok).sql(sqlDeleteGroup).vars({ groupId }).executeOk()) {
        const QVariantList vars = { Group::groupBit(groupId) };

        // Delete the Group from Programs and Scenarios
        ok = DbQuery(sqliteDb()).sql(sqlDeleteAppGroup).vars(vars).executeOk()
                && saveScenariosGroup(groupId, /*enabled=*/false);
    }

    endTransaction(ok);

    if (ok) {
        emit groupRemoved(groupId);

        updateDriverGroups();
    }

    return ok;
}

bool ConfGroupManager::updateGroupName(quint8 groupId, const QString &groupName)
{
    if (!executeWrite(sqlUpdateGroupName, { groupId, groupName }))
        return false;

    emit groupUpdated();

    return true;
}

bool ConfGroupManager::updateGroupEnabled(quint8 groupId, bool enabled)
{
    if (!executeWrite(sqlUpdateGroupEnabled, { groupId, enabled }))
        return false;

    applyEnabledGroups();

    return true;
}

quint32 ConfGroupManager::enabledGroupsMask() const
{
    return DbQuery(sqliteDb())
            .sql(sqlSelectEnabledGroupsMask)
            .vars({ ConfUtil::groupMaxCount() })
            .execute()
            .toUInt();
}

bool ConfGroupManager::saveEnabledGroupsMask(quint32 groupsMask)
{
    return DbQuery(sqliteDb()).sql(sqlUpdateEnabledGroupsMask).vars({ groupsMask }).executeOk();
}

void ConfGroupManager::applyEnabledGroups()
{
    emit groupUpdated();

    updateDriverGroupFlags(); // the Groups' Time Periods may keep them inactive
}

bool ConfGroupManager::loadGroupById(Group &group, int groupId) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectGroupById).vars({ groupId }).prepareRow(stmt))
        return false;

    fillGroup(group, stmt);

    return true;
}

bool ConfGroupManager::walkGroups(const std::function<walkGroupsCallback> &func) const
{
    return DbQuery(sqliteDb()).sql(sqlSelectGroups).walkRows([&](const SqliteStmt &stmt) {
        Group group;
        fillGroup(group, stmt);

        return func(group);
    });
}

void ConfGroupManager::updateDriverGroups()
{
    const quint32 activeMask = activeGroupsMask();

    ConfBuffer confBuf;

    confBuf.writeGroups(*this, activeMask);

    if (driverWriteGroups(confBuf)) {
        m_driverActiveMask = activeMask;
    }
}

void ConfGroupManager::updateDriverGroupFlags()
{
    const quint32 activeMask = activeGroupsMask();

    if (activeMask == m_driverActiveMask)
        return;

    ConfBuffer confBuf;

    confBuf.writeGroupFlags(activeMask);

    if (driverWriteGroups(confBuf, /*onlyFlags=*/true)) {
        m_driverActiveMask = activeMask;
    }
}

quint32 ConfGroupManager::activeGroupsMask() const
{
    auto confTimePeriodManager = Fort::confTimePeriodManager();

    quint32 activeMask = 0;

    walkGroups([&](Group &group) -> bool {
        if (Q_UNLIKELY(group.groupId <= 0 || group.groupId > ConfUtil::groupMaxCount()))
            return true; // skip an out of range Group

        if (group.enabled
                && confTimePeriodManager->isTimePeriodActive(group.periodEnabled, group.periodId)) {
            activeMask |= Group::groupBit(group.groupId);
        }

        return true;
    });

    return activeMask;
}

void ConfGroupManager::setupGroupNamesCache()
{
    connect(this, &ConfGroupManager::groupRemoved, this, &ConfGroupManager::clearGroupNamesCache);
    connect(this, &ConfGroupManager::groupUpdated, this, &ConfGroupManager::clearGroupNamesCache);
}

void ConfGroupManager::clearGroupNamesCache()
{
    m_groupNamesCache.clear();
}

bool ConfGroupManager::saveGroup(Group &group, bool isNew)
{
    bool ok = true;

    beginWriteTransaction();

    if (isNew) {
        group.groupId = DbQuery(sqliteDb(), &ok)
                                .sql(sqlSelectGroupIds)
                                .vars({ ConfUtil::groupMaxCount() })
                                .getFreeId(/*maxId=*/ConfUtil::groupMaxCount());

        // Else the Group is off in the other Scenarios
        ok = ok && saveScenariosGroup(group.groupId, group.enabled);
    }

    if (ok) {
        const QVariantList vars = {
            group.groupId,
            group.groupName,
            group.notes,
            group.enabled,
            group.exclusive,
            group.periodEnabled,
            DbVar::nullable(group.periodId),
            DbVar::nullable(group.ruleId),
            DateUtil::now(),
        };

        DbQuery(sqliteDb(), &ok)
                .sql(isNew ? sqlInsertGroup : sqlUpdateGroup)
                .vars(vars)
                .executeOk();
    }

    endTransaction(ok);

    return ok;
}

bool ConfGroupManager::saveScenariosGroup(quint8 groupId, bool enabled)
{
    const quint32 groupBit = Group::groupBit(groupId);

    return DbQuery(sqliteDb())
            .sql(sqlUpdateScenariosGroup)
            .vars({ groupBit, enabled ? groupBit : 0 })
            .executeOk();
}

void ConfGroupManager::fillGroup(Group &group, const SqliteStmt &stmt)
{
    group.groupId = stmt.columnInt64(0);
    group.enabled = stmt.columnBool(1);
    group.exclusive = stmt.columnBool(2);
    group.periodEnabled = stmt.columnBool(3);
    group.groupName = stmt.columnText(4);
    group.notes = stmt.columnText(5);
    group.periodId = stmt.columnInt(6);
    group.ruleId = stmt.columnInt64(7);
    group.modTime = stmt.columnDateTime(8);
}
