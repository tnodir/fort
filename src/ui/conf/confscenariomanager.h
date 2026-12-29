#ifndef CONFSCENARIOMANAGER_H
#define CONFSCENARIOMANAGER_H

#include <QObject>

#include <functional>

#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>

#include "confmanagerbase.h"

class Scenario;

using walkScenariosCallback = bool(const Scenario &scenario);

class ConfScenarioManager : public ConfManagerBase, public IocService
{
    Q_OBJECT

public:
    explicit ConfScenarioManager(QObject *parent = nullptr);
    CLASS_DELETE_COPY_MOVE(ConfScenarioManager)

    // The current settings' values, to be added by addScenario().
    // The initial Auto-Learn is Ask to Connect in it
    Scenario newScenario() const;

    virtual bool addScenario(Scenario &scenario);

    // Saves the edited fields only: the others may be changed since the original was loaded.
    // The active Scenario's ones are applied to the current settings
    virtual bool updateScenario(const Scenario &scenario, const Scenario &original);

    // The active Scenario is switched to the default one first
    virtual bool deleteScenario(quint8 scenarioId);

    // Saves the current settings' values to the active Scenario and applies the other one's.
    // The left one's Change Time is updated only if its values were changed.
    // The initial Auto-Learn is saved as Ask to Connect
    virtual bool switchScenario(quint8 scenarioId);

    // The ini's active Scenario may be missing: by an edited ini or another DB
    void resetMissingScenario();

    // The active Scenario has the current settings' values: the ones in its row are stale.
    // The flags missing in a Scenario are the current ones, as on the switch to it
    bool loadScenarioById(Scenario &scenario, int scenarioId) const;

    bool walkScenarios(const std::function<walkScenariosCallback> &func) const;

signals:
    void scenarioAdded();
    void scenarioRemoved(quint8 scenarioId);
    void scenarioUpdated(quint8 scenarioId);

private:
    static bool isActiveScenario(quint8 scenarioId);

    static void fillCurrentValues(Scenario &scenario);
    static void endInitialAutoLearn(Scenario &scenario);
    static void fillScenario(Scenario &scenario, const SqliteStmt &stmt);

    // The values are of the row only: stale for the active Scenario
    bool loadScenarioRow(Scenario &scenario, int scenarioId) const;

    bool saveScenario(const Scenario &scenario, bool isNew);

    bool applyScenario(const Scenario &scenario, quint32 oldGroupsOnMask);
};

#endif // CONFSCENARIOMANAGER_H
