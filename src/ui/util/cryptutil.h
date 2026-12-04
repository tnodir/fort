#ifndef CRYPTUTIL_H
#define CRYPTUTIL_H

#include <QByteArray>

class CryptUtil
{
public:
    // Encrypted by DPAPI for the local machine: any user of it can decrypt the data
    static bool protectData(const QByteArray &data, QByteArray &out);
    static bool unprotectData(const QByteArray &data, QByteArray &out);
};

#endif // CRYPTUTIL_H
