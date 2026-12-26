#ifndef SERVICEPIPE_H
#define SERVICEPIPE_H

#include <QString>

#include <util/classhelpers.h>

// The first instance of the service's pipe: its access rights are the ones of the whole pipe.
// Needed only until the server listens on the same name.
class ServicePipe final
{
public:
    explicit ServicePipe() = default;
    ~ServicePipe();
    CLASS_DELETE_COPY_MOVE(ServicePipe)

    QString errorString() const { return m_errorString; }

    // Fails, if the pipe exists already
    bool create(const QString &name);

private:
    void *m_handle = nullptr;

    QString m_errorString;
};

#endif // SERVICEPIPE_H
