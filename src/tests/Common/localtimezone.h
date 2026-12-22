#pragma once

#include <QByteArray>

#include <time.h>

// Sets the C runtime's time zone, used by Qt for the local time
class LocalTimeZone
{
public:
    explicit LocalTimeZone(const QByteArray &tz) : m_oldTz(qgetenv(envName)) { set(tz); }
    ~LocalTimeZone() { set(m_oldTz); }

    Q_DISABLE_COPY_MOVE(LocalTimeZone)

private:
    static void set(const QByteArray &tz)
    {
        qputenv(envName, tz);
        _tzset();
    }

private:
    static constexpr char envName[] = "TZ";

    const QByteArray m_oldTz;
};
