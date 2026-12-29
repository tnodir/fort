#include "confscenariomanager.h"

#include <QLoggingCategory>

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <conf/firewallconf.h>
#include <conf/inioptions.h>
#include <conf/scenario.h>
#include <fortglobal.h>
#include <util/dateutil.h>
#include <util/json/jsonutil.h>

#include "confgroupmanager.h"
#include "confmanager.h"

namespace {

const QLoggingCategory LC("confScenario");

#define SELECT_SCENARIO_FIELDS                                                                     \
    "    t.scenario_id,"                                                                           \
    "    t.proxy_all,"                                                                             \
    "    t.proxy_id,"                                                                              \
    "    t.groups_on_mask,"                                                                        \
    "    t.name,"                                                                                  \
    "    t.notes,"                                                                                 \
    "    t.flags,"                                                                                 \
    "    t.mod_time"

const char *const sqlSelectScenarios = "SELECT" SELECT_SCENARIO_FIELDS "  FROM scenario t"
                                       "  ORDER BY t.scenario_id;";

const char *const sqlSelectScenarioById = "SELECT" SELECT_SCENARIO_FIELDS "  FROM scenario t"
                                          "  WHERE t.scenario_id = ?1;";

const char *const sqlSelectScenarioIds = "SELECT scenario_id FROM scenario"
                                         "  WHERE scenario_id <= ?1 ORDER BY scenario_id;";

const char *const sqlInsertScenario =
        "INSERT INTO scenario(scenario_id, proxy_all, proxy_id, groups_on_mask, name, notes,"
        "    flags, mod_time)"
        "  VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8);";

const char *const sqlUpdateScenario = "UPDATE scenario"
                                      "  SET proxy_all = ?2, proxy_id = ?3, groups_on_mask = ?4,"
                                      "    name = ?5, notes = ?6, flags = ?7, mod_time = ?8"
                                      "  WHERE scenario_id = ?1;";

const char *const sqlDeleteScenario = "DELETE FROM scenario WHERE scenario_id = ?1;";

QVariantMap flagsFromJson(const QString &json)
{
    QString errorString;
    const QVariantMap flags = JsonUtil::jsonToVariant(json.toUtf8(), errorString).toMap();

    if (!errorString.isEmpty()) {
        qCWarning(LC) << "Flags error:" << errorString;
    }

    return flags;
}

}

ConfScenarioManager::ConfScenarioManager(QObject *parent) : ConfManagerBase(parent) { }

Scenario ConfScenarioManager::newScenario() const
{
    Scenario scenario;
    fillCurrentValues(scenario);
    endInitialAutoLearn(scenario);

    return scenario;
}

bool ConfScenarioManager::addScenario(Scenario &scenario)
{
    bool ok = beginWriteTransaction();

    if (ok) {
        scenario.scenarioId = DbQuery(sqliteDb(), &ok)
                                      .sql(sqlSelectScenarioIds)
                                      .vars({ Scenario::MaxCount })
                                      .getFreeId(/*maxId=*/Scenario::MaxCount);
    }

    scenario.modTime = DateUtil::now();

    ok = ok && saveScenario(scenario, /*isNew=*/true);

    endTransaction(ok);

    if (ok) {
        emit scenarioAdded();
    }

    return ok;
}

bool ConfScenarioManager::updateScenario(const Scenario &scenario, const Scenario &original)
{
    Scenario saved;
    if (!loadScenarioById(saved, scenario.scenarioId))
        return false;

    const Scenario old = saved;
    saved.takeEdited(scenario, original);
    saved.modTime = DateUtil::now();

    const bool toApply = isActiveScenario(saved.scenarioId) && !saved.isValuesEqual(old);

    bool ok = beginWriteTransaction() && saveScenario(saved, /*isNew=*/false);

    if (toApply) {
        ok = ok && Fort::confGroupManager()->saveEnabledGroupsMask(saved.groupsOnMask);
    }

    endTransaction(ok);

    if (!ok)
        return false;

    if (toApply) {
        ok = applyScenario(saved, old.groupsOnMask);
    }

    emit scenarioUpdated(saved.scenarioId);

    return ok;
}

bool ConfScenarioManager::deleteScenario(quint8 scenarioId)
{
    if (scenarioId == Scenario::DefaultId)
        return false;

    if (isActiveScenario(scenarioId) && !switchScenario(Scenario::DefaultId))
        return false;

    if (!executeWrite(sqlDeleteScenario, { scenarioId }))
        return false;

    emit scenarioRemoved(scenarioId);

    return true;
}

bool ConfScenarioManager::switchScenario(quint8 scenarioId)
{
    if (isActiveScenario(scenarioId))
        return true;

    Scenario scenario;
    Scenario savedScenario;
    if (!loadScenarioById(scenario, scenarioId)
            || !loadScenarioRow(savedScenario, Fort::conf().scenarioId()))
        return false;

    Scenario oldScenario = savedScenario;
    fillCurrentValues(oldScenario);
    endInitialAutoLearn(oldScenario);

    if (!oldScenario.isValuesEqual(savedScenario)) {
        oldScenario.modTime = DateUtil::now();
    }

    bool ok = beginWriteTransaction() && saveScenario(oldScenario, /*isNew=*/false)
            && Fort::confGroupManager()->saveEnabledGroupsMask(scenario.groupsOnMask);

    endTransaction(ok);

    if (!ok)
        return false;

    return applyScenario(scenario, oldScenario.groupsOnMask);
}

void ConfScenarioManager::resetMissingScenario()
{
    auto &conf = Fort::conf();

    Scenario scenario;
    if (loadScenarioById(scenario, conf.scenarioId()))
        return;

    conf.setScenarioId(Scenario::DefaultId);

    Fort::confManager()->saveFlags();
}

bool ConfScenarioManager::loadScenarioById(Scenario &scenario, int scenarioId) const
{
    if (!loadScenarioRow(scenario, scenarioId))
        return false;

    if (isActiveScenario(scenario.scenarioId)) {
        fillCurrentValues(scenario);
    }

    return true;
}

bool ConfScenarioManager::walkScenarios(const std::function<walkScenariosCallback> &func) const
{
    return DbQuery(sqliteDb()).sql(sqlSelectScenarios).walkRows([&](const SqliteStmt &stmt) {
        Scenario scenario;
        fillScenario(scenario, stmt);

        if (isActiveScenario(scenario.scenarioId)) {
            fillCurrentValues(scenario);
        }

        return func(scenario);
    });
}

bool ConfScenarioManager::isActiveScenario(quint8 scenarioId)
{
    return Fort::conf().scenarioId() == scenarioId;
}

void ConfScenarioManager::fillCurrentValues(Scenario &scenario)
{
    const auto &conf = Fort::conf();

    scenario.defaultProxy = conf.defaultProxy();
    scenario.groupsOnMask = Fort::confGroupManager()->enabledGroupsMask();
    scenario.flags = conf.scenarioFlags();
}

// Its default duration is lost on leaving the mode: entered again, it would have no limit
void ConfScenarioManager::endInitialAutoLearn(Scenario &scenario)
{
    if (!Fort::conf().allowAllNew() || !Fort::ini().isInitialAutoLearn())
        return;

    FirewallConf conf(scenario.flags);
    conf.setFilterMode(FirewallConf::ModeAskToConnect);

    scenario.flags = conf.scenarioFlags();
}

void ConfScenarioManager::fillScenario(Scenario &scenario, const SqliteStmt &stmt)
{
    scenario.scenarioId = stmt.columnInt(0);
    scenario.defaultProxy = {
        .allPrograms = stmt.columnBool(1),
        .proxyId = quint8(stmt.columnInt(2)),
    };
    scenario.groupsOnMask = stmt.columnUInt(3);
    scenario.name = stmt.columnText(4);
    scenario.notes = stmt.columnText(5);
    scenario.flags = Fort::conf().scenarioFlags();
    scenario.flags.insert(flagsFromJson(stmt.columnText(6)));
    scenario.modTime = stmt.columnDateTime(7);
}

bool ConfScenarioManager::loadScenarioRow(Scenario &scenario, int scenarioId) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectScenarioById).vars({ scenarioId }).prepareRow(stmt))
        return false;

    fillScenario(scenario, stmt);

    return true;
}

bool ConfScenarioManager::saveScenario(const Scenario &scenario, bool isNew)
{
    const QVariantList vars = {
        scenario.scenarioId,
        scenario.defaultProxy.allPrograms,
        DbVar::nullable(scenario.defaultProxy.proxyId),
        scenario.groupsOnMask,
        scenario.name,
        scenario.notes,
        JsonUtil::variantToJsonText(scenario.flags),
        scenario.modTime,
    };

    return DbQuery(sqliteDb())
            .sql(isNew ? sqlInsertScenario : sqlUpdateScenario)
            .vars(vars)
            .executeOk();
}

// The Groups are saved already, with the Scenario's row
bool ConfScenarioManager::applyScenario(const Scenario &scenario, quint32 oldGroupsOnMask)
{
    auto &conf = Fort::conf();

    conf.setScenarioFlags(scenario.flags);
    conf.setDefaultProxy(scenario.defaultProxy);
    conf.setScenarioId(scenario.scenarioId);

    const bool ok = Fort::confManager()->saveFlags();

    if (scenario.groupsOnMask != oldGroupsOnMask) {
        Fort::confGroupManager()->applyEnabledGroups();
    }

    return ok;
}
