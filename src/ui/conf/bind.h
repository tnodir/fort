#ifndef BIND_H
#define BIND_H

#include <QDateTime>
#include <QObject>

// The network interface, which its Programs' connections are bound to
class Bind
{
public:
    enum Field : qint8 {
        FieldNone = -1,
        FieldName = 0,
        FieldAdapter,
    };

    bool isEqual(const Bind &o) const;

    // Returns the first invalid field
    Field validate() const;

public:
    bool bindUdp = true; // bind UDP too, else it's blocked

    quint8 bindId = 0;

    QString name;
    QString adapterGuid;

    QDateTime modTime;
};

#endif // BIND_H
