#ifndef DATEUTIL_H
#define DATEUTIL_H

#include <QDateTime>
#include <QLocale>
#include <QObject>
#include <QString>

class DateUtil : public QObject
{
    Q_OBJECT

public:
    static QDateTime now();

    static QDateTime startOfDayUTC(const QDate &date);

    static QDateTime dateTimeUTC(qint64 unixTime);

    static qint64 getUnixTime();
    static qint64 toUnixTime(qint32 unixHour);

    static qint32 getUnixHour(qint64 unixTime);
    static qint32 getUnixDay(qint64 unixTime);
    static qint32 getUnixMonth(qint64 unixTime, int monthStart = 1);

    static qint32 addUnixMonths(qint32 unixHour, int months);

    static QString formatTime(qint64 unixTime);
    static QString formatHour(qint64 unixTime);

    // Of the getUnixDay()'s and getUnixMonth()'s time: the local date's midnight in UTC
    static QString formatDay(qint64 unixTime);
    static QString formatMonth(qint64 unixTime);

    static QString formatDateTime(qint64 unixTime, const QString &format);

    static QString formatPeriod(const QString &from, const QString &to);

    static QString formatTime(quint8 hour, quint8 minute);
    static QString reformatTime(const QString &time);

    static QString localeDateTime(
            const QDateTime &dateTime, QLocale::FormatType format = QLocale::ShortFormat);

    static QTime currentTime();
    static QTime midnightTime();

    static QTime parseTime(const QString &time);

    // In format "HH:mm", the time invalid when the text isn't
    static QString timeText(const QTime &time);
    static QTime parseTimeText(const QString &text);

    // Monday = 1 << 0, ..., Sunday = 1 << 6
    static quint8 weekDayBit(int dayOfWeek);

    // In format "d" or "d-d" (Monday = 1), the mask 0 when the text isn't
    static quint8 parseWeekDays(const QString &text);

    static QTime timeLeft(const QDateTime &dateTime, const QDateTime &fromDateTime = now());
    static QString formatTimeLeft(const QTime &time);

    static QString formatMinutes(int minutes);
    static QString formatDuration(qint64 secs);
};

#endif // DATEUTIL_H
