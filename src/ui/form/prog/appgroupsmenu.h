#ifndef APPGROUPSMENU_H
#define APPGROUPSMENU_H

#include <QVector>

#include <form/controls/focusablemenu.h>

QT_FORWARD_DECLARE_CLASS(QCheckBox)
QT_FORWARD_DECLARE_CLASS(QVBoxLayout)

struct GroupRow;

// The programs' Groups: the ones of all the programs are checked, of some partially checked
class AppGroupsMenu : public FocusableMenu
{
    Q_OBJECT

public:
    explicit AppGroupsMenu(QWidget *parent = nullptr);

    void setAppIdList(const QVector<qint64> &appIdList);

signals:
    void groupSwitched(const QVector<qint64> &appIdList, quint8 groupId, bool enabled);

private:
    void setupUi();

    void updateGroupMasks();
    Qt::CheckState groupCheckState(quint8 groupId) const;

    QCheckBox *createGroupCheckBox(const GroupRow &groupRow);

private:
    quint32 m_allGroups = 0; // of all the programs
    quint32 m_anyGroups = 0; // of any program

    QVBoxLayout *m_groupsLayout = nullptr;

    QVector<qint64> m_appIdList;
};

#endif // APPGROUPSMENU_H
