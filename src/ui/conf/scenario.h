#ifndef SCENARIO_H
#define SCENARIO_H

#include <QCoreApplication>
#include <QDateTime>
#include <QVariantMap>

#include "defaultproxy.h"

// The settings' values switched at once
class Scenario
{
    Q_DECLARE_TR_FUNCTIONS(Scenario)

public:
    static constexpr quint8 DefaultId = 1; // never deleted
    static constexpr int MaxCount = 32;

    static QString defaultName();

    // The name to show: the default Scenario may have no own one
    QString displayName() const;

    bool isEqual(const Scenario &o) const;
    bool isValuesEqual(const Scenario &o) const;

    // Takes the edited fields only, the flags by their whole groups
    void takeEdited(const Scenario &edited, const Scenario &original);

public:
    quint8 scenarioId = 0;

    DefaultProxy defaultProxy;

    quint32 groupsOnMask = 0; // the enabled Groups' bits

    QString name;
    QString notes;

    QVariantMap flags; // FirewallConf::scenarioFlags()

    QDateTime modTime;
};

#endif // SCENARIO_H
