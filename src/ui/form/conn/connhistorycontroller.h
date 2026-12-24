#ifndef CONNHISTORYCONTROLLER_H
#define CONNHISTORYCONTROLLER_H

#include <form/basecontroller.h>

class ConnHistoryController : public BaseController
{
    Q_OBJECT

public:
    explicit ConnHistoryController(QObject *parent = nullptr);

    bool saveHistEnabled(bool enabled);

    void clearHistory();
    void clearAppHistory(const QString &appPath);

protected:
    QString errorTitle() const override;
};

#endif // CONNHISTORYCONTROLLER_H
