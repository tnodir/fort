#pragma once

#include <googletest.h>

#include <model/pendingconncards.h>

class PendingConnCardsTest : public Test
{
    // Test interface
protected:
    static ConnRow conn(qint64 connId, quint16 remotePort, quint32 pid = 1);

    qint64 currentId() const { return m_cards.current().connRow().connId; }

protected:
    PendingConnCards m_cards;
};

ConnRow PendingConnCardsTest::conn(qint64 connId, quint16 remotePort, quint32 pid)
{
    ConnRow conn;
    conn.appAsked = true;
    conn.connId = connId;
    conn.pid = pid;
    conn.ipProto = 6;
    conn.localPort = quint16(50000 + connId);
    conn.remotePort = remotePort;
    conn.remoteIp = {};
    return conn;
}

TEST_F(PendingConnCardsTest, sameTargetIsOneCard)
{
    auto conn2 = conn(2, 443);
    conn2.remoteHost = "b.com";
    conn2.appAsked = false;

    auto conn1 = conn(1, 443);
    conn1.remoteHost = "a.com";

    m_cards.setConns({ conn1, conn2, conn(3, 80), conn(4, 443, /*pid=*/2) });

    ASSERT_EQ(m_cards.count(), 3);

    const auto card = m_cards.current();
    ASSERT_EQ(card.connIds(), QVector<qint64>({ 1, 2 }));
    ASSERT_EQ(card.hostNames(), QStringList({ "a.com", "b.com" }));
    ASSERT_FALSE(card.appAsked());
}

TEST_F(PendingConnCardsTest, inboundTargetIsLocalPort)
{
    auto a = conn(1, 1000);
    auto b = conn(2, 2000);
    a.inbound = b.inbound = true;

    ASSERT_FALSE(PendingConnCards::isSameTarget(a, b));

    b.localPort = a.localPort;
    ASSERT_TRUE(PendingConnCards::isSameTarget(a, b));

    b.inbound = false;
    ASSERT_FALSE(PendingConnCards::isSameTarget(a, b));
}

TEST_F(PendingConnCardsTest, newConnsKeepCurrent)
{
    m_cards.setConns({ conn(2, 80), conn(3, 443) });
    m_cards.move(1);
    ASSERT_EQ(currentId(), 3);

    m_cards.setConns({ conn(1, 22), conn(2, 80), conn(3, 443), conn(4, 53) });
    ASSERT_EQ(currentId(), 3);
    ASSERT_EQ(m_cards.currentIndex(), 2);
    ASSERT_EQ(m_cards.count(), 4);
}

TEST_F(PendingConnCardsTest, timedOutCurrentIsKept)
{
    m_cards.setConns({ conn(1, 80), conn(2, 443), conn(3, 53) });
    m_cards.move(1);

    m_cards.setConns({ conn(1, 80), conn(3, 53) });
    ASSERT_EQ(currentId(), 2);
    ASSERT_EQ(m_cards.currentIndex(), 1);
    ASSERT_FALSE(m_cards.current().pending);

    // The same target is paused again
    m_cards.setConns({ conn(1, 80), conn(3, 53), conn(4, 443) });
    ASSERT_EQ(currentId(), 4);
    ASSERT_TRUE(m_cards.current().pending);

    // The left one is forgotten
    m_cards.setConns({ conn(1, 80), conn(3, 53) });
    m_cards.move(-1);
    ASSERT_EQ(currentId(), 3);
    ASSERT_EQ(m_cards.count(), 2);
}

TEST_F(PendingConnCardsTest, leaveTimedOutCurrent)
{
    m_cards.setConns({ conn(1, 80) });

    m_cards.setConns({});
    ASSERT_EQ(m_cards.count(), 1);
    ASSERT_FALSE(m_cards.hasPending());

    m_cards.moveToPending();
    ASSERT_EQ(currentId(), 1);

    m_cards.setConns({ conn(2, 443) });
    ASSERT_EQ(currentId(), 1);

    m_cards.moveToPending();
    ASSERT_EQ(currentId(), 2);
    ASSERT_EQ(m_cards.count(), 1);
}

TEST_F(PendingConnCardsTest, decidedIsReplacedByNext)
{
    const QVector<ConnRow> conns = { conn(1, 80), conn(2, 443), conn(3, 443), conn(4, 53) };

    m_cards.setConns(conns);
    m_cards.move(1);

    // One of the connections isn't decided
    m_cards.setDecided({ 2 });
    ASSERT_EQ(m_cards.currentIndex(), 1);
    ASSERT_EQ(m_cards.current().connIds(), QVector<qint64>({ 3 }));

    m_cards.setDecided({ 3 });
    ASSERT_EQ(currentId(), 4);

    // Not deleted from the DB yet
    m_cards.setConns(conns);
    ASSERT_EQ(m_cards.count(), 2);
    ASSERT_EQ(currentId(), 4);

    // The first one after the last one
    m_cards.setDecided({ 4 });
    ASSERT_EQ(currentId(), 1);

    m_cards.setDecided({ 1 });
    ASSERT_EQ(m_cards.count(), 0);
    ASSERT_TRUE(m_cards.current().isNull());
}

TEST_F(PendingConnCardsTest, partlyDecidedIsOfTheLeft)
{
    auto conn1 = conn(1, 443);
    conn1.remoteHost = "a.com";
    conn1.appAsked = false;

    auto conn2 = conn(2, 443);
    conn2.remoteHost = "b.com";

    m_cards.setConns({ conn1, conn2 });
    ASSERT_FALSE(m_cards.current().appAsked());

    m_cards.setDecided({ 1 });
    ASSERT_EQ(m_cards.count(), 1);
    ASSERT_EQ(currentId(), 2);

    const auto card = m_cards.current();
    ASSERT_TRUE(card.appAsked());
    ASSERT_EQ(card.connRow().localPort, conn2.localPort);
    ASSERT_EQ(card.hostNames(), QStringList({ "b.com" }));
    ASSERT_EQ(card.connIds(), QVector<qint64>({ 2 }));
}

TEST_F(PendingConnCardsTest, appAskedConnIds)
{
    auto conn2 = conn(2, 443);
    conn2.appAsked = false;

    auto conn4 = conn(4, 53);
    conn4.appAsked = false;

    m_cards.setConns({ conn(1, 80), conn2, conn(3, 443), conn4 });
    ASSERT_TRUE(m_cards.hasRuleAskedPending());
    ASSERT_EQ(m_cards.appAskedConnIds(), QVector<qint64>({ 1, 3 }));

    m_cards.setDecided(m_cards.appAskedConnIds());
    ASSERT_EQ(m_cards.count(), 2);
    ASSERT_EQ(currentId(), 2);
    ASSERT_FALSE(m_cards.current().appAsked());

    // Timed out
    m_cards.setConns({ conn2 });
    ASSERT_TRUE(m_cards.hasRuleAskedPending());
    m_cards.setConns({});
    ASSERT_FALSE(m_cards.hasRuleAskedPending());
}

TEST_F(PendingConnCardsTest, deletedBeforeDecidedIsReplacedByNext)
{
    m_cards.setConns({ conn(1, 80), conn(2, 443), conn(3, 443), conn(4, 53) });
    m_cards.move(1);

    // The connections are deleted from the DB one by one before the decision's end
    m_cards.setConns({ conn(1, 80), conn(3, 443), conn(4, 53) });
    m_cards.setConns({ conn(1, 80), conn(4, 53) });
    ASSERT_FALSE(m_cards.current().pending);

    m_cards.setDecided({ 2, 3 });
    ASSERT_EQ(m_cards.count(), 2);
    ASSERT_EQ(currentId(), 4);
    ASSERT_TRUE(m_cards.current().pending);
}

TEST_F(PendingConnCardsTest, processConnIds)
{
    m_cards.setConns({ conn(1, 80), conn(2, 443, /*pid=*/2), conn(3, 443) });

    ASSERT_EQ(m_cards.processConnIds(1), QVector<qint64>({ 1, 3 }));

    m_cards.setDecided(m_cards.processConnIds(1));
    ASSERT_EQ(currentId(), 2);
}
