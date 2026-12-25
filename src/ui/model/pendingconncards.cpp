#include "pendingconncards.h"

#include <algorithm>
#include <tuple>

#include <util/net/netutil.h>

bool PendingConnCard::appAsked() const
{
    return std::all_of(connRows.begin(), connRows.end(),
            [](const ConnRow &connRow) { return connRow.appAsked; });
}

QStringList PendingConnCard::hostNames() const
{
    QStringList hostNames;

    for (const auto &connRow : connRows) {
        if (!connRow.remoteHost.isEmpty() && !hostNames.contains(connRow.remoteHost)) {
            hostNames.append(connRow.remoteHost);
        }
    }

    return hostNames;
}

QVector<qint64> PendingConnCard::connIds() const
{
    QVector<qint64> connIds;

    for (const auto &connRow : connRows) {
        connIds.append(connRow.connId);
    }

    return connIds;
}

bool PendingConnCards::hasPending() const
{
    return std::any_of(m_cards.begin(), m_cards.end(),
            [](const PendingConnCard &card) { return card.pending; });
}

bool PendingConnCards::hasRuleAskedPending() const
{
    return std::any_of(m_cards.begin(), m_cards.end(),
            [](const PendingConnCard &card) { return card.pending && !card.appAsked(); });
}

void PendingConnCards::clear()
{
    m_index = -1;
    m_decidedConnIds.clear();
    m_cards.clear();
}

void PendingConnCards::setConns(const QVector<ConnRow> &connRows)
{
    const PendingConnCard card = current();

    forgetDeleted(connRows);

    m_cards.clear();

    for (const auto &connRow : connRows) {
        if (!m_decidedConnIds.contains(connRow.connId)) {
            addConn(connRow);
        }
    }

    keepCurrent(card);
}

void PendingConnCards::setDecided(const QVector<qint64> &connIds)
{
    for (const qint64 connId : connIds) {
        m_decidedConnIds.insert(connId);
    }

    for (int i = m_cards.size() - 1; i >= 0; --i) {
        removeDecidedConns(i);
    }

    // The next card is of the same index, else the first one
    if (m_index >= m_cards.size()) {
        m_index = m_cards.isEmpty() ? -1 : 0;
    }
}

QVector<qint64> PendingConnCards::appAskedConnIds() const
{
    QVector<qint64> connIds;

    for (const auto &card : m_cards) {
        for (const auto &connRow : card.connRows) {
            if (connRow.appAsked) {
                connIds.append(connRow.connId);
            }
        }
    }

    return connIds;
}

QVector<qint64> PendingConnCards::processConnIds(quint32 pid) const
{
    QVector<qint64> connIds;

    for (const auto &card : m_cards) {
        if (card.connRow().pid == pid) {
            connIds.append(card.connIds());
        }
    }

    return connIds;
}

bool PendingConnCards::canMove(int offset) const
{
    const int index = m_index + offset;

    return index >= 0 && index < m_cards.size();
}

void PendingConnCards::move(int offset)
{
    if (!canMove(offset))
        return;

    const int oldIndex = m_index;

    m_index += offset;

    if (!m_cards.at(oldIndex).pending) {
        removeCardAt(oldIndex);
    }
}

void PendingConnCards::moveToPending()
{
    if (current().pending || !hasPending())
        return;

    // The only no longer pending card is the current one
    move(canMove(1) ? 1 : -1);
}

bool PendingConnCards::isSameTarget(const Conn &a, const Conn &b)
{
    const auto target = [](const Conn &conn) {
        return std::tuple(conn.pid, conn.ipProto, conn.inbound, conn.targetPort());
    };

    return target(a) == target(b)
            && NetUtil::compareIps(a.remoteIp, a.isIPv6, b.remoteIp, b.isIPv6) == 0;
}

void PendingConnCards::forgetDeleted(const QVector<ConnRow> &connRows)
{
    QSet<qint64> connIds;

    for (const auto &connRow : connRows) {
        connIds.insert(connRow.connId);
    }

    m_decidedConnIds.intersect(connIds);
}

void PendingConnCards::addConn(const ConnRow &connRow)
{
    const int index = targetIndex(connRow);

    if (index < 0) {
        m_cards.append({ .pending = true, .connRows = { connRow } });
    } else {
        m_cards[index].connRows.append(connRow);
    }
}

void PendingConnCards::keepCurrent(PendingConnCard card)
{
    if (card.isNull()) {
        m_index = m_cards.isEmpty() ? -1 : 0;
        return;
    }

    m_index = targetIndex(card.connRow());
    if (m_index >= 0)
        return;

    // No longer pending: its connections may be set as decided later
    card.pending = false;

    const qint64 connId = card.connRow().connId;

    const auto it = std::find_if(m_cards.cbegin(), m_cards.cend(),
            [&](const PendingConnCard &c) { return c.connRow().connId > connId; });

    m_index = int(std::distance(m_cards.cbegin(), it));

    m_cards.insert(m_index, card);
}

void PendingConnCards::removeDecidedConns(int index)
{
    auto &card = m_cards[index];

    card.connRows.removeIf(
            [&](const ConnRow &connRow) { return m_decidedConnIds.contains(connRow.connId); });

    if (card.isNull()) {
        removeCardAt(index);
    }
}

void PendingConnCards::removeCardAt(int index)
{
    m_cards.removeAt(index);

    if (index < m_index) {
        --m_index;
    }
}

int PendingConnCards::targetIndex(const Conn &conn) const
{
    const auto it = std::find_if(m_cards.cbegin(), m_cards.cend(),
            [&](const PendingConnCard &card) { return isSameTarget(card.connRow(), conn); });

    return (it != m_cards.cend()) ? int(std::distance(m_cards.cbegin(), it)) : -1;
}
