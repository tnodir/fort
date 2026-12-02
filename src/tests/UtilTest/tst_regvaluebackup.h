#pragma once

#include <QDebug>

#include <googletest.h>

#include <util/regkey.h>
#include <util/regvaluebackup.h>

namespace {

inline constexpr char regTestAppKey[] = "FortFirewallTest";
inline constexpr char regTestKey[] = R"(SOFTWARE\FortFirewallTest)";

inline constexpr char regTestValue[] = "Value";
inline constexpr char regTestBackup[] = "_Fort_Value";

}

class RegValueBackupTest : public Test
{
    // Test interface
protected:
    void SetUp();
    void TearDown();

    void removeTestKey();

    void setUserValue(const QVariant &value);

    // The key is opened anew, as after the process's restart
    bool trackValue(const QVariant &value);
    bool revertValue(const QVariant &value);

    QVariant value() const;
    bool hasBackup() const;
};

void RegValueBackupTest::SetUp()
{
    removeTestKey();

    const RegKey reg(RegKey::HKCU, regTestKey, RegKey::DefaultCreate);

    ASSERT_FALSE(reg.isNull());
}

void RegValueBackupTest::TearDown()
{
    removeTestKey();
}

void RegValueBackupTest::removeTestKey()
{
    RegKey reg(RegKey::HKCU, "SOFTWARE", RegKey::DefaultReadWrite);
    reg.removeRecursively(regTestAppKey);
}

void RegValueBackupTest::setUserValue(const QVariant &value)
{
    RegKey reg(RegKey::HKCU, regTestKey, RegKey::DefaultReadWrite);

    ASSERT_TRUE(reg.setValue(regTestValue, value));
}

bool RegValueBackupTest::trackValue(const QVariant &value)
{
    RegKey reg(RegKey::HKCU, regTestKey, RegKey::DefaultReadWrite);

    return RegValueBackup(reg, regTestValue, regTestBackup, value).track();
}

bool RegValueBackupTest::revertValue(const QVariant &value)
{
    RegKey reg(RegKey::HKCU, regTestKey, RegKey::DefaultReadWrite);

    return RegValueBackup(reg, regTestValue, regTestBackup, value).revert();
}

QVariant RegValueBackupTest::value() const
{
    const RegKey reg(RegKey::HKCU, regTestKey);

    return reg.value(regTestValue);
}

bool RegValueBackupTest::hasBackup() const
{
    const RegKey reg(RegKey::HKCU, regTestKey);

    return reg.contains(regTestBackup);
}

TEST_F(RegValueBackupTest, absentValueRemoved)
{
    ASSERT_TRUE(trackValue(1));
    ASSERT_EQ(value(), QVariant(1));
    ASSERT_TRUE(hasBackup());

    ASSERT_TRUE(revertValue(1));
    ASSERT_FALSE(value().isValid());
    ASSERT_FALSE(hasBackup());
}

TEST_F(RegValueBackupTest, oldValueRestored)
{
    setUserValue(0);

    ASSERT_TRUE(trackValue(1));
    ASSERT_EQ(value(), QVariant(1));

    ASSERT_TRUE(revertValue(1));
    ASSERT_EQ(value(), QVariant(0));
    ASSERT_FALSE(hasBackup());
}

TEST_F(RegValueBackupTest, sameValueKept)
{
    setUserValue(1);

    ASSERT_TRUE(trackValue(1));
    ASSERT_FALSE(hasBackup());

    ASSERT_TRUE(revertValue(1));
    ASSERT_EQ(value(), QVariant(1));
}

// A crashed process's value isn't taken for the old one
TEST_F(RegValueBackupTest, setAgainKeepsBackup)
{
    setUserValue(0);

    ASSERT_TRUE(trackValue(1));
    ASSERT_TRUE(trackValue(1));

    ASSERT_TRUE(revertValue(1));
    ASSERT_EQ(value(), QVariant(0));
}

// The user's change isn't reverted
TEST_F(RegValueBackupTest, changedValueKept)
{
    setUserValue(0);

    ASSERT_TRUE(trackValue(1));
    setUserValue(2);

    ASSERT_TRUE(revertValue(1));
    ASSERT_EQ(value(), QVariant(2));
    ASSERT_FALSE(hasBackup());
}

// The user's change is the value to revert to
TEST_F(RegValueBackupTest, changedValueTrackedAgain)
{
    setUserValue(0);

    ASSERT_TRUE(trackValue(1));
    setUserValue(2);
    ASSERT_TRUE(trackValue(1));

    ASSERT_TRUE(revertValue(1));
    ASSERT_EQ(value(), QVariant(2));
    ASSERT_FALSE(hasBackup());
}

TEST_F(RegValueBackupTest, revertWithoutBackup)
{
    ASSERT_TRUE(revertValue(1));
    ASSERT_FALSE(value().isValid());

    ASSERT_TRUE(trackValue(1));
    ASSERT_TRUE(revertValue(1));
    ASSERT_TRUE(revertValue(1));
    ASSERT_FALSE(value().isValid());
}

TEST_F(RegValueBackupTest, revertOfAbsentKeyFails)
{
    RegKey reg(RegKey::HKCU, R"(SOFTWARE\FortFirewallTest\Absent)", RegKey::DefaultReadWrite);
    ASSERT_TRUE(reg.isNull());

    ASSERT_FALSE(RegValueBackup(reg, regTestValue, regTestBackup, 1).revert());
}
