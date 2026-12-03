#ifndef HOSTINFO_H
#define HOSTINFO_H

#include <QDeadlineTimer>
#include <QString>

class HostInfo
{
public:
    QDeadlineTimer lookupDeadline; // the address is looked up again after it
    QString hostName;
};

#endif // HOSTINFO_H
