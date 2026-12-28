#ifndef CONFZONEMANAGER_H
#define CONFZONEMANAGER_H

#include <QHash>
#include <QObject>

#include <functional>

#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>

#include "confmanagerbase.h"

class Zone;

using walkZonesCallback = bool(const Zone &zone);

class ConfZoneManager : public ConfManagerBase, public IocService
{
    Q_OBJECT

public:
    explicit ConfZoneManager(QObject *parent = nullptr);
    CLASS_DELETE_COPY_MOVE(ConfZoneManager)

    void setUp() override;

    QString zoneNameById(quint8 zoneId);
    QStringList zoneNamesByMask(quint32 zonesMask);

    ConfUsages zoneUsages(quint8 zoneId) const;

    virtual bool addOrUpdateZone(Zone &zone);
    virtual bool deleteZone(quint8 zoneId);
    virtual bool updateZoneName(quint8 zoneId, const QString &zoneName);
    virtual bool updateZoneEnabled(quint8 zoneId, bool enabled);

    // The Zone has the source of the run
    bool updateZoneResult(const Zone &zone);

    bool loadZoneById(Zone &zone, int zoneId) const;

    bool walkZones(const std::function<walkZonesCallback> &func) const;

    // The SELECT of fillZone()'s columns, without WHERE and ORDER BY
    static QString sqlSelectZones();
    // From the columns of sqlSelectZones()
    static void fillZone(Zone &zone, const SqliteStmt &stmt);

    void updateDriverZones(quint32 zonesMask, quint32 enabledMask, quint32 dataSize,
            const QList<QByteArray> &zonesData);

signals:
    void zoneAdded();
    void zoneRemoved(quint8 zoneId);
    void zoneUpdated();

private:
    bool isZoneSourceActual(const Zone &zone) const;

    bool updateDriverZoneFlag(quint8 zoneId, bool enabled);

    void updateDnsBlockZones();

    void setupZoneNamesCache();
    void clearZoneNamesCache();

private:
    mutable QHash<quint8, QString> m_zoneNamesCache;
};

#endif // CONFZONEMANAGER_H
