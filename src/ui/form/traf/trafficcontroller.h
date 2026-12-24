#ifndef TRAFFICCONTROLLER_H
#define TRAFFICCONTROLLER_H

#include <form/basecontroller.h>
#include <stat/statapp.h>

class TrafficController : public BaseController
{
    Q_OBJECT

public:
    explicit TrafficController(QObject *parent = nullptr);

    void flushTraffic();
    void clearTraffic();
    void deleteStatApp(const StatApp &app);
    void resetAppTotals();
};

#endif // TRAFFICCONTROLLER_H
