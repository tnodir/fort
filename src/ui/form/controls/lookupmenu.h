#ifndef LOOKUPMENU_H
#define LOOKUPMENU_H

#include <QMenu>

#include <functional>
#include <optional>

#include <util/conf/conn.h>
#include <util/net/lookupservice.h>

// The user's web services for the current connection's address, host name and port
class LookupMenu : public QMenu
{
    Q_OBJECT

public:
    explicit LookupMenu(
            const std::function<std::optional<Conn>()> &connFunc, QWidget *parent = nullptr);

    void retranslateUi();

    void setConnSelected(bool selected);

private:
    void setupUi();
    void setupActions();
    void addServiceAction(int index);
    void setupIpShortcut();

    void updateActions();

private:
    std::function<std::optional<Conn>()> m_connFunc;

    QList<LookupService> m_services; // by the actions
};

#endif // LOOKUPMENU_H
