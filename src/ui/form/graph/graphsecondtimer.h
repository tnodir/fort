#ifndef GRAPHSECONDTIMER_H
#define GRAPHSECONDTIMER_H

#include <QTimer>

// Times out right after each second's start
class GraphSecondTimer : public QTimer
{
    Q_OBJECT

public:
    explicit GraphSecondTimer(QObject *parent = nullptr);

    void startSeconds();
};

#endif // GRAPHSECONDTIMER_H
