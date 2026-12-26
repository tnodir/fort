#ifndef NETADDRESSWATCHER_H
#define NETADDRESSWATCHER_H

#include <QObject>

#include <util/classhelpers.h>

// Of the network interfaces' unicast addresses
class NetAddressWatcher : public QObject
{
    Q_OBJECT

public:
    explicit NetAddressWatcher(QObject *parent = nullptr);
    ~NetAddressWatcher() override;
    CLASS_DELETE_COPY_MOVE(NetAddressWatcher)

    bool start();
    void stop();

signals:
    // In the object's thread
    void addressesChanged();

private:
    void *m_handle = nullptr;
};

#endif // NETADDRESSWATCHER_H
