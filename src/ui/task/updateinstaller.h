#ifndef UPDATEINSTALLER_H
#define UPDATEINSTALLER_H

#include <QString>

struct UpdateInstaller
{
    bool operator==(const UpdateInstaller &o) const = default;

    QString url;
    int size = 0;
    QString checksum; // SHA-256
};

#endif // UPDATEINSTALLER_H
