#include "countryrange.h"

#include <algorithm>

#if QT_VERSION < QT_VERSION_CHECK(6, 2, 0)
#    include <QHash>

#    include <qt_windows.h>
#else
#    include <QLocale>
#endif

#include <common/fortconf.h>
#include <common/fortcountry.h>

#include <util/conf/confdata.h>
#include <util/fileutil.h>

namespace {

// An upper case letter, 0 if it isn't a letter
char upperLetter(char c)
{
    if (c >= 'a' && c <= 'z') {
        return char(c - 'a' + 'A');
    }

    return (c >= 'A' && c <= 'Z') ? c : 0;
}

#if QT_VERSION < QT_VERSION_CHECK(6, 2, 0)
using GeoIdHash = QHash<quint16, GEOID>;

// Like QLocale::territoryToString()
inline constexpr LANGID geoNameLangId = MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US);

GeoIdHash *g_enumGeoIds = nullptr;

BOOL CALLBACK enumGeoIdProc(GEOID geoId)
{
    WCHAR iso2[3];
    if (GetGeoInfoW(geoId, GEO_ISO2, iso2, 3, 0) != 3)
        return TRUE;

    // Territories may share their country's ISO2 code with greater GeoIDs (AU: Coral Sea Islands
    // on Win7): keep the first one
    const quint16 code = FORT_COUNTRY_CODE(iso2[0], iso2[1]);
    if (!g_enumGeoIds->contains(code)) {
        g_enumGeoIds->insert(code, geoId);
    }
    return TRUE;
}

GeoIdHash loadGeoIds()
{
    GeoIdHash geoIds;

    g_enumGeoIds = &geoIds;
    EnumSystemGeoID(GEOCLASS_NATION, 0, enumGeoIdProc);
    g_enumGeoIds = nullptr;

    return geoIds;
}

QString countryNameByCode(quint16 code)
{
    static const GeoIdHash g_geoIds = loadGeoIds();

    const GEOID geoId = g_geoIds.value(code, GEOID_NOT_AVAILABLE);
    if (geoId == GEOID_NOT_AVAILABLE)
        return {};

    WCHAR name[128];
    const int len = GetGeoInfoW(geoId, GEO_FRIENDLYNAME, name, int(std::size(name)), geoNameLangId);

    return (len > 1) ? QString::fromWCharArray(name, len - 1) : QString();
}
#else
QString countryNameByCode(quint16 code)
{
    const QLocale::Territory territory = QLocale::codeToTerritory(CountryRange::codeText(code));
    if (territory == QLocale::AnyTerritory)
        return {};

    return QLocale::territoryToString(territory);
}
#endif

}

CountryRange::CountryRange(QObject *parent) : TextRange(parent) { }

bool CountryRange::isEmpty() const
{
    return m_codes.isEmpty();
}

int CountryRange::sizeToWrite() const
{
    return int(FORT_CONF_RULE_FILTER_COUNTRY_SIZE(m_codes.size()));
}

void CountryRange::clear()
{
    TextRange::clear();

    m_codes.clear();
}

void CountryRange::toList(QStringList &list) const
{
    for (const quint16 code : m_codes) {
        list << codeText(code);
    }
}

void CountryRange::write(ConfData &confData) const
{
    confData.writeCountryRange(*this);
}

quint16 CountryRange::parseCode(QByteArrayView text)
{
    if (text.size() != 2)
        return 0;

    const char c1 = upperLetter(text[0]);
    const char c2 = upperLetter(text[1]);

    return (c1 != 0 && c2 != 0) ? FORT_COUNTRY_CODE(c1, c2) : 0;
}

QString CountryRange::codeText(quint16 code)
{
    if (code == 0)
        return {};

    const QChar chars[] = { QChar(code >> 8), QChar(code & 0xFF) };

    return QString(chars, 2);
}

QString CountryRange::countryName(quint16 code)
{
    if (code == 0)
        return {};

    if (code == FORT_COUNTRY_UNKNOWN) {
        return tr("Unknown");
    }

    return countryNameByCode(code);
}

QString CountryRange::countryIconPath(quint16 code)
{
    if (code == 0)
        return {};

    const QString iconPath = ":/flags/" + codeText(code).toLower() + ".png";

    return FileUtil::fileExists(iconPath) ? iconPath : QString();
}

TextRange::ParseError CountryRange::parseText(const QString &text)
{
    const quint16 code = parseCode(text.toLatin1());
    if (code == 0)
        return ErrorBadText;

    const auto it = std::lower_bound(m_codes.begin(), m_codes.end(), code);
    if (it == m_codes.end() || *it != code) {
        m_codes.insert(it, code);
    }

    return ErrorOk;
}
