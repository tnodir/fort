#ifndef APPPARSEOPTIONS_H
#define APPPARSEOPTIONS_H

#include <QMap>
#include <QObject>
#include <QVarLengthArray>

#include <common/fortconf.h>

#include "addressrange.h"

struct AppEntryData
{
    FORT_APP_DATA appData;

    QByteArray ruleData; // the Program's Network Filters' rule, written after the path
};

// The publisher's wildcard or prefix path: the driver takes the first matching one
struct PublisherAppKey
{
    bool operator<(const PublisherAppKey &o) const;

    bool isTrusted = false; // the trusted publisher's entry, not a Program's mask

    quint16 publisherId = 0;

    QString path;
};

using addrranges_arr_t = QVarLengthArray<AddressRange, 2>;
using appdata_map_t = QMap<QString, AppEntryData>;
using publisher_appdata_map_t = QMap<PublisherAppKey, AppEntryData>;

class AppParseOptions
{
public:
    appdata_map_t &appsMap(bool isWild, bool isPrefix);
    quint32 &appsSize(bool isWild, bool isPrefix);

public:
    bool procWild = false;
    bool proxyApps = false;
    bool bindApps = false;
    bool fileChecks = false;

    quint32 wildAppsSize = 0;
    quint32 prefixAppsSize = 0;
    quint32 publisherAppsSize = 0;
    quint32 exeAppsSize = 0;

    appdata_map_t wildAppsMap;
    appdata_map_t prefixAppsMap;
    publisher_appdata_map_t publisherAppsMap;
    appdata_map_t exeAppsMap;
};

#endif // APPPARSEOPTIONS_H
