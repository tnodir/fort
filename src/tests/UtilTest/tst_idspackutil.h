#pragma once

#include <QVector>

#include <googletest.h>

#include <util/idspackutil.h>

class IdsPackUtilTest : public Test
{
    // Test interface
protected:
    void SetUp() { }
    void TearDown() { }
};

TEST_F(IdsPackUtilTest, runs)
{
    const QVector<qint64> ids = { 1, 2, 3, 4, 6, 8, 9, 300, 301, 302 };

    const QByteArray data = IdsPackUtil::packIds({ 302, 1, 9, 2, 3, 4, 6, 8, 8, 300, 301 });

    // +1 -4 +2 +2 -2 +291 -3: a byte each, but +291
    ASSERT_EQ(data.size(), 8);

    QVector<qint64> unpacked;
    ASSERT_TRUE(IdsPackUtil::unpackIds(data, unpacked, /*idMax=*/302));
    ASSERT_EQ(unpacked, ids);
}

TEST_F(IdsPackUtilTest, sparse)
{
    QVector<qint64> ids;
    for (qint64 id = 1; id <= 100000; ++id) {
        ids.append(id * 2);
    }

    const QByteArray data = IdsPackUtil::packIds(ids);

    ASSERT_EQ(data.size(), ids.size());

    QVector<qint64> unpacked;
    ASSERT_TRUE(IdsPackUtil::unpackIds(data, unpacked, /*idMax=*/200000));
    ASSERT_EQ(unpacked, ids);
}

TEST_F(IdsPackUtilTest, large)
{
    const QVector<qint64> ids = { 1, 0x7FFFFFFFFFFFFFF0LL, 0x7FFFFFFFFFFFFFF1LL };

    QVector<qint64> unpacked;
    ASSERT_TRUE(IdsPackUtil::unpackIds(
            IdsPackUtil::packIds(ids), unpacked, /*idMax=*/0x7FFFFFFFFFFFFFFFLL));
    ASSERT_EQ(unpacked, ids);
}

TEST_F(IdsPackUtilTest, empty)
{
    const QByteArray data = IdsPackUtil::packIds({});

    ASSERT_TRUE(data.isEmpty());

    QVector<qint64> unpacked = { 1 };
    ASSERT_TRUE(IdsPackUtil::unpackIds(data, unpacked, /*idMax=*/0));
    ASSERT_TRUE(unpacked.isEmpty());
}

TEST_F(IdsPackUtilTest, overIdMax)
{
    QVector<qint64> unpacked;

    // The id
    ASSERT_FALSE(IdsPackUtil::unpackIds(IdsPackUtil::packIds({ 5 }), unpacked, /*idMax=*/4));

    // The run's end
    ASSERT_FALSE(IdsPackUtil::unpackIds(IdsPackUtil::packIds({ 3, 4, 5 }), unpacked, 4));
    ASSERT_TRUE(IdsPackUtil::unpackIds(IdsPackUtil::packIds({ 3, 4, 5 }), unpacked, 5));
}

TEST_F(IdsPackUtilTest, invalid)
{
    QVector<qint64> unpacked;

    // A run without its first id: -3
    ASSERT_FALSE(IdsPackUtil::unpackIds(QByteArray("\x05", 1), unpacked, 100));

    // A run after a run: +1 -3 -3
    ASSERT_FALSE(IdsPackUtil::unpackIds(QByteArray("\x02\x05\x05", 3), unpacked, 100));

    // A run of 1: +1 -1
    ASSERT_FALSE(IdsPackUtil::unpackIds(QByteArray("\x02\x01", 2), unpacked, 100));

    // A zero delta: +1 0
    ASSERT_FALSE(IdsPackUtil::unpackIds(QByteArray("\x02\x00", 2), unpacked, 100));

    // A truncated varint
    ASSERT_FALSE(IdsPackUtil::unpackIds(QByteArray("\x02\x80", 2), unpacked, 100));

    // A huge run: +1 -(2^62)
    ASSERT_FALSE(IdsPackUtil::unpackIds(
            QByteArray("\x02\xFF\xFF\xFF\xFF\xFF\xFF\xFF\xFF\x7F", 10), unpacked, 100));
}
