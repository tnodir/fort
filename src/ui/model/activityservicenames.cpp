#include "activityservicenames.h"

#include <manager/serviceinfomanager.h>
#include <util/fileutil.h>

#include "activitysnapshot.h"

namespace {

// Returns true when a process isn't known by the previous read
bool collectSvcHostProcs(const QHash<quint32, ActivityProcRow> &procs,
        const QHash<quint32, QString> &prevNames, QHash<quint32, QString> &names)
{
    bool hasNew = false;

    for (const auto &row : procs) {
        if (!FileUtil::isSvcHostExe(row.path))
            continue;

        const auto it = prevNames.constFind(row.pid);
        const bool isNew = (it == prevNames.cend());

        hasNew |= isNew;

        names.insert(row.pid, isNew ? QString() : *it);
    }

    return hasNew;
}

void loadServiceNames(QHash<quint32, QString> &names)
{
    const auto processServices = ServiceInfoManager::loadProcessServiceNames();

    for (auto it = names.begin(); it != names.end(); ++it) {
        *it = processServices.value(it.key()).join(", ");
    }
}

}

void ActivityServiceNames::fill(QHash<quint32, ActivityProcRow> &procs)
{
    QHash<quint32, QString> names;

    if (collectSvcHostProcs(procs, m_names, names)) {
        loadServiceNames(names);
    }

    for (auto it = names.cbegin(); it != names.cend(); ++it) {
        procs[it.key()].serviceNames = *it;
    }

    m_names = std::move(names);
}
