#ifndef APPLISTMODELDATA_H
#define APPLISTMODELDATA_H

#include <QModelIndex>
#include <QObject>

class App;

class AppListModelData
{
public:
    explicit AppListModelData(
            const App &app, const QModelIndex &index = {}, int role = Qt::DisplayRole);

    // The Program's name and icon, without a valid one they are of the path
    static QString appNameOf(const App &app, const QString &path);
    static QIcon appIconOf(const App &app, const QString &path);

    int role() const { return m_role; }
    const QModelIndex &index() const { return m_index; }
    const App &app() const { return m_app; }

    int column() const { return index().column(); }

    QString appActionIconPath() const;
    QString appScheduleIconPath() const;

    QColor appActionColor() const;
    QVariant appVirusTotalColor() const;

    bool appFileExists() const;
    QIcon appIcon() const;
    QIcon appZonesIcon() const;
    QIcon appFiltersIcon() const;
    QIcon appRuleIcon() const;
    QIcon appGroupsIcon() const;
    QIcon appSpeedLimitsIcon() const;
    QIcon appProxyIcon() const;
    QIcon appBindIcon() const;
    QIcon appScheduledIcon() const;
    QIcon appActionIcon() const;

    QVariant dataDecorationIcon() const;
    QVariant dataForeground() const;
    QVariant dataFont() const;
    QVariant dataDisplayRow() const;

private:
    int m_role = Qt::DisplayRole;
    const QModelIndex &m_index;
    const App &m_app;
};

#endif // APPLISTMODELDATA_H
