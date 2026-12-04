#pragma once

#include <googletest.h>

#include <util/cryptutil.h>

class CryptUtilTest : public Test
{
};

TEST_F(CryptUtilTest, protectRoundtrip)
{
    const QByteArray data = "pass\xD0\x9F";

    QByteArray encrypted;
    ASSERT_TRUE(CryptUtil::protectData(data, encrypted));
    ASSERT_FALSE(encrypted.contains(data));

    QByteArray decrypted;
    ASSERT_TRUE(CryptUtil::unprotectData(encrypted, decrypted));
    ASSERT_EQ(decrypted, data);
}

TEST_F(CryptUtilTest, unprotectBadData)
{
    QByteArray decrypted = "old";
    ASSERT_FALSE(CryptUtil::unprotectData("not encrypted", decrypted));
    ASSERT_TRUE(decrypted.isEmpty());
}
