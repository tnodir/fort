#include "scenarioscontroller.h"

#include <conf/confscenariomanager.h>
#include <conf/firewallconf.h>
#include <conf/inioptions.h>
#include <conf/scenario.h>
#include <fortglobal.h>

using namespace Fort;

ScenariosController::ScenariosController(QObject *parent) : BaseController(parent) { }

QString ScenariosController::learntAppsDeletedWarning(int scenarioId)
{
    Scenario scenario;
    if (!confScenarioManager()->loadScenarioById(scenario, scenarioId))
        return {};

    return learntAppsDeletedWarningByFlags(scenario.flags);
}

QString ScenariosController::learntAppsDeletedWarning(
        const Scenario &edited, const Scenario &original)
{
    if (edited.scenarioId != conf().scenarioId())
        return {};

    // As they will be saved: the current ones may be changed since the original was loaded
    QVariantMap flags = conf().scenarioFlags();
    flags.insert(FirewallConf::editedScenarioFlags(edited.flags, original.flags));

    return learntAppsDeletedWarningByFlags(flags);
}

QString ScenariosController::switchQuestion(const QString &scenarioName, const QString &warning)
{
    const QString question = tr("Are you sure to select the \"%1\"?").arg(scenarioName);

    return warning.isEmpty() ? question : question + "\n\n" + warning;
}

QString ScenariosController::learntAppsDeletedWarningByFlags(const QVariantMap &scenarioFlags)
{
    // The learnt programs are deleted on leaving the Auto-Learn
    if (!ini().progRemoveLearntApps() || !conf().allowAllNew())
        return {};

    if (FirewallConf(scenarioFlags).allowAllNew())
        return {};

    return tr("The Auto-Learn mode will be left: the learnt programs will be deleted.");
}

QString ScenariosController::errorTitle() const
{
    return tr("Scenario Configuration Error");
}

bool ScenariosController::addScenario(Scenario &scenario)
{
    return checkResult(confScenarioManager()->addScenario(scenario), tr("Cannot add Scenario"));
}

bool ScenariosController::updateScenario(const Scenario &scenario, const Scenario &original)
{
    return checkResult(
            confScenarioManager()->updateScenario(scenario, original), tr("Cannot edit Scenario"));
}

void ScenariosController::deleteScenario(int scenarioId)
{
    checkResult(confScenarioManager()->deleteScenario(scenarioId), tr("Cannot delete Scenario"));
}

void ScenariosController::switchScenario(int scenarioId)
{
    checkResult(confScenarioManager()->switchScenario(scenarioId), tr("Cannot switch Scenario"));
}
