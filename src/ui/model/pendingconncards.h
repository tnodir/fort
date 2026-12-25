#ifndef PENDINGCONNCARDS_H
#define PENDINGCONNCARDS_H

#include <QSet>
#include <QStringList>
#include <QVector>

#include "connlistmodel.h"

// The pending connections of the same process, protocol, address and port: decided at once
struct PendingConnCard
{
    bool isNull() const { return connRows.isEmpty(); }

    bool appAsked() const; // all of them

    ConnRow connRow() const { return connRows.value(0); } // the oldest one

    QStringList hostNames() const; // the recorded ones
    QVector<qint64> connIds() const;

    bool pending = false; // else no longer pending: kept only as the current one
    QVector<ConnRow> connRows; // ascending by conn_id
};

// The pending connections shown by one card at a time. The current card is changed by the user only
// (by a decision or a move): the new connections and the timeouts don't replace it
class PendingConnCards
{
public:
    int count() const { return m_cards.size(); }
    int currentIndex() const { return m_index; }

    PendingConnCard current() const { return m_cards.value(m_index); }

    bool hasPending() const;

    // The program's action doesn't decide them
    bool hasRuleAskedPending() const;

    void clear();

    // The pending connections, ascending by conn_id
    void setConns(const QVector<ConnRow> &connRows);

    // The decided connections are pending in the DB till their deletion
    void setDecided(const QVector<qint64> &connIds);

    QVector<qint64> appAskedConnIds() const;
    QVector<qint64> processConnIds(quint32 pid) const;

    bool canMove(int offset) const;
    void move(int offset);

    // Leave the no longer pending card
    void moveToPending();

    static bool isSameTarget(const Conn &a, const Conn &b);

private:
    void forgetDeleted(const QVector<ConnRow> &connRows);

    void addConn(const ConnRow &connRow);
    void keepCurrent(PendingConnCard card);

    void removeDecidedConns(int index);
    void removeCardAt(int index);

    int targetIndex(const Conn &conn) const;

private:
    int m_index = -1;

    QSet<qint64> m_decidedConnIds;

    QVector<PendingConnCard> m_cards; // ascending by the oldest conn_id
};

#endif // PENDINGCONNCARDS_H
