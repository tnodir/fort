#ifndef SCENARIOSCONTROLLER_H
#define SCENARIOSCONTROLLER_H

#include <form/basecontroller.h>

class Scenario;

class ScenariosController : public BaseController
{
    Q_OBJECT

public:
    explicit ScenariosController(QObject *parent = nullptr);

    // Empty, if the switch to the Scenario doesn't delete the learnt programs
    static QString learntAppsDeletedWarning(int scenarioId);
    // The same for the edit of the active Scenario
    static QString learntAppsDeletedWarning(const Scenario &edited, const Scenario &original);

    static QString switchQuestion(const QString &scenarioName, const QString &warning);

protected:
    QString errorTitle() const override;

public slots:
    bool addScenario(Scenario &scenario);
    bool updateScenario(const Scenario &scenario, const Scenario &original);
    void deleteScenario(int scenarioId);
    void switchScenario(int scenarioId);

private:
    static QString learntAppsDeletedWarningByFlags(const QVariantMap &scenarioFlags);
};

#endif // SCENARIOSCONTROLLER_H
