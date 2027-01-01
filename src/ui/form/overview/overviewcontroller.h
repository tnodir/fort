#ifndef OVERVIEWCONTROLLER_H
#define OVERVIEWCONTROLLER_H

#include <form/basecontroller.h>

class OverviewModel;

class OverviewController : public BaseController
{
    Q_OBJECT

public:
    explicit OverviewController(QObject *parent = nullptr);

    OverviewModel *overviewModel() const { return m_overviewModel; }

    void initialize();

    // Opens the window, where the problem can be solved
    void activateItem(int row);

private:
    OverviewModel *m_overviewModel = nullptr;
};

#endif // OVERVIEWCONTROLLER_H
