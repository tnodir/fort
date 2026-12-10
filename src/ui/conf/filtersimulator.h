#ifndef FILTERSIMULATOR_H
#define FILTERSIMULATOR_H

#include <QByteArray>
#include <QString>

#include <driver/drivercommon.h>
#include <util/conf/confbuffer.h>
#include <util/net/hostmatcher.h>

#include "filtersimconn.h"

// Filters a connection by the conf, Zones, Rules and Groups written as for the driver
class FilterSimulator
{
public:
    QString errorMessage() const { return m_errorMessage; }

    bool writeConf();

    void simulate(FilterSimConn &simConn) const;

    // The process's file as the Service checks it for the path's Program, the given values applied
    static void fillConnFile(FilterSimConn &simConn, quint32 appId);

    // Filters the App's connection as the driver redirects and filters it; its real_path for the
    // path() filters is set by the caller (DriverCommon::ConnRealPath)
    static void simulateConn(const DriverCommon::ConnFilterConf &cf, FilterSimConn &simConn,
            const FORT_CONF_APP_FIND_RESULT &app, const HostMatch &allHostMatch);

    // Whether the result changes when the remote IP is of all host() filters' names and Hosts
    // Zones
    static bool isConnHostDependent(DriverCommon::ConnFilterConf cf, const FilterSimConn &simConn,
            const FORT_CONF_APP_FIND_RESULT &app, const HostMatch &allHostMatch);

private:
    void readCountryTable();

    bool writeRules();

    // The remote IP's country as the driver finds it: 0 without the countries' table
    quint16 connCountry(const FORT_CONF_META_CONN &conn) const;

    DriverCommon::ConnFilterConf connFilterConf() const;

private:
    QString m_errorMessage;

    QByteArray m_countryTable; // empty: not loaded

    // The names and the Hosts Zones, which the driver adds the IPs to; empty while the DNS
    // Forwarder doesn't receive the system's queries
    HostMatch m_allHostMatch;

    ConfBuffer m_confBuf;
    ConfBuffer m_zonesBuf;
    ConfBuffer m_rulesBuf;
    ConfBuffer m_groupsBuf;
};

#endif // FILTERSIMULATOR_H
