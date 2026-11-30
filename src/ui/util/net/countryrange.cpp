#include "countryrange.h"

#include <algorithm>

#include <common/fortconf.h>
#include <common/fortcountry.h>

#include <util/conf/confdata.h>

#include "countrytablebuilder.h"

namespace {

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
        const QChar chars[] = { QChar(code >> 8), QChar(code & 0xFF) };

        list << QString(chars, 2);
    }
}

void CountryRange::write(ConfData &confData) const
{
    confData.writeCountryRange(*this);
}

TextRange::ParseError CountryRange::parseText(const QString &text)
{
    const quint16 code = CountryTableBuilder::parseCode(text.toLatin1());
    if (code == 0)
        return ErrorBadText;

    const auto it = std::lower_bound(m_codes.begin(), m_codes.end(), code);
    if (it == m_codes.end() || *it != code) {
        m_codes.insert(it, code);
    }

    return ErrorOk;
}
