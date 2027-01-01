#include "arearange.h"

#include <common/fortconf.h>

#include <util/conf/confdata.h>

namespace {

struct AreaName
{
    quint8 id;
    const char *name;
};

// An area's first name is the main one
inline constexpr AreaName g_areaNames[] = {
    { FORT_RULE_FILTER_AREA_LOCALHOST, "Localhost" },
    { FORT_RULE_FILTER_AREA_LAN, "LAN" },
    { FORT_RULE_FILTER_AREA_INET, "Internet" },
    { FORT_RULE_FILTER_AREA_INET, "INET" },
};

}

AreaRange::AreaRange(QObject *parent) : TextRange(parent) { }

bool AreaRange::isEmpty() const
{
    return !(isLocalhost() || isLan() || isInet());
}

void AreaRange::clear()
{
    TextRange::clear();

    m_isLocalhost = false;
    m_isLan = false;
    m_isInet = false;
}

void AreaRange::toList(QStringList &list) const
{
    if (isLocalhost()) {
        list << "LOCALHOST";
    }
    if (isLan()) {
        list << "LAN";
    }
    if (isInet()) {
        list << "INET";
    }
}

QString AreaRange::areaName(quint8 areaId)
{
    for (const auto &area : g_areaNames) {
        if (area.id == areaId) {
            return area.name;
        }
    }

    return {};
}

quint8 AreaRange::areaIdByName(const QString &name)
{
    for (const auto &area : g_areaNames) {
        if (name.compare(QLatin1String(area.name), Qt::CaseInsensitive) == 0) {
            return area.id;
        }
    }

    return 0;
}

TextRange::ParseError AreaRange::parseText(const QString &text)
{
    switch (areaIdByName(text)) {
    case FORT_RULE_FILTER_AREA_LOCALHOST: {
        m_isLocalhost = true;
    } break;
    case FORT_RULE_FILTER_AREA_LAN: {
        m_isLan = true;
    } break;
    case FORT_RULE_FILTER_AREA_INET: {
        m_isInet = true;
    } break;
    default:
        return ErrorBadText;
    }

    return ErrorOk;
}

void AreaRange::write(ConfData &confData) const
{
    confData.writeAreaRange(*this);
}
