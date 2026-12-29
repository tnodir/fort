#include "scenario.h"

#include "firewallconf.h"

QString Scenario::displayName() const
{
    return (name.isEmpty() && scenarioId == DefaultId) ? tr("Default") : name;
}

bool Scenario::isValuesEqual(const Scenario &o) const
{
    return defaultProxy == o.defaultProxy && groupsOnMask == o.groupsOnMask && flags == o.flags;
}

void Scenario::takeEdited(const Scenario &edited, const Scenario &original)
{
    if (edited.defaultProxy != original.defaultProxy) {
        defaultProxy = edited.defaultProxy;
    }

    const quint32 editedGroups = edited.groupsOnMask ^ original.groupsOnMask;
    groupsOnMask = (groupsOnMask & ~editedGroups) | (edited.groupsOnMask & editedGroups);

    if (edited.name != original.name) {
        name = edited.name;
    }
    if (edited.notes != original.notes) {
        notes = edited.notes;
    }

    flags.insert(FirewallConf::editedScenarioFlags(edited.flags, original.flags));
}
