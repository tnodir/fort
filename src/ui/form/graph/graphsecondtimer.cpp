#include "graphsecondtimer.h"

#include <QDateTime>

GraphSecondTimer::GraphSecondTimer(QObject *parent) : QTimer(parent)
{
    setSingleShot(true);
    setTimerType(Qt::PreciseTimer);

    connect(this, &QTimer::timeout, this, &GraphSecondTimer::startSeconds);
}

void GraphSecondTimer::startSeconds()
{
    const int msecs = int(QDateTime::currentMSecsSinceEpoch() % 1000);

    start(1000 - msecs + 10);
}
