#include "activitylistens.h"

namespace {

// The written sockets' rows absent from the poll
QList<quint64> closedListenIds(
        const QHash<TcpListener, quint64> &written, const QHash<TcpListener, quint64> &polled)
{
    QList<quint64> ids;

    for (auto it = written.cbegin(); it != written.cend(); ++it) {
        if (!polled.contains(it.key())) {
            ids.append(it.value());
        }
    }

    return ids;
}

}

ActivityListensChanges ActivityListens::compare(const QList<TcpListener> &listeners)
{
    ActivityListensChanges changes;

    for (const TcpListener &listener : listeners) {
        // Listed twice
        if (changes.listens.contains(listener))
            continue;

        quint64 listenId = m_listens.value(listener);

        if (listenId == 0) {
            listenId = ++m_lastId;
            changes.newListens.append({ .listener = listener, .id = listenId });
        }

        changes.listens.insert(listener, listenId);
    }

    changes.closedIds = closedListenIds(m_listens, changes.listens);

    return changes;
}

// The processes' PIDs may be reused before the next poll
void ActivityListens::commitRemovedProcs()
{
    if (m_removedPids.isEmpty())
        return;

    m_listens.removeIf([&](const auto &it) { return m_removedPids.contains(it.key().pid); });

    m_removedPids.clear();
}

void ActivityListens::clear()
{
    m_listens.clear();
    m_removedPids.clear();
}
