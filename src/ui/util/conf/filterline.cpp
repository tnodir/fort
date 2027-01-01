#include "filterline.h"

#include <common/fortconf.h>

namespace {

// The types of the named filters, by FORT_RULE_FILTER_TYPE_*
inline constexpr int filterTypesCount = FORT_RULE_FILTER_TYPE_PORT_TCP;

// The lines' list and the line's one
inline constexpr int topListsCount = 2;

QStringList valuesList(const RuleFilter *filter, QString (*valueText)(QStringView))
{
    if (!filter)
        return {};

    QStringList list;
    for (const QStringView value : filter->values) {
        list << valueText(value);
    }

    return list;
}

}

FilterLine::FilterLine(const QString &text) : FilterLine(FilterLineText(text)) { }

FilterLine::FilterLine(const FilterLineText &text) :
    m_text(text), m_filterIndexes(filterTypesCount, -1)
{
}

bool FilterLine::parse()
{
    m_extraFilterIndex = -1;
    m_filterIndexes.fill(-1);

    m_parser.setText(m_text.text());
    if (!m_parser.parse())
        return false;

    for (int i = 0, n = m_parser.ruleFilters().size(); i < n; ++i) {
        addFilterIndex(i);
    }

    return true;
}

void FilterLine::addFilterIndex(int index)
{
    const RuleFilter &ruleFilter = m_parser.ruleFilters()[index];

    if (ruleFilter.isTypeList() && index < topListsCount)
        return;

    // Not the lists and e.g. "tcp(80)"
    const bool isNamedType = (ruleFilter.type >= 0 && ruleFilter.type < filterTypesCount);

    const bool isExtra = !isNamedType || m_filterIndexes[ruleFilter.type] >= 0;

    if (isExtra && m_extraFilterIndex < 0) {
        m_extraFilterIndex = index;
    }

    if (isNamedType) {
        m_filterIndexes[ruleFilter.type] = index;
    }
}

bool FilterLine::isSingleLine() const
{
    const auto &ruleFilters = m_parser.ruleFilters();

    if (ruleFilters.size() <= 1)
        return true;

    // The lines' list has only the line's list
    const RuleFilter &line = ruleFilters[1];

    return line.isTypeList() && line.filterListCount == ruleFilters.size() - 2;
}

const RuleFilter *FilterLine::filter(qint8 type) const
{
    return filterAt(m_filterIndexes.value(type, -1));
}

const RuleFilter *FilterLine::extraFilter() const
{
    return filterAt(m_extraFilterIndex);
}

const RuleFilter *FilterLine::filterAt(int index) const
{
    return (index >= 0) ? &m_parser.ruleFilters()[index] : nullptr;
}

QStringList FilterLine::values(const RuleFilter *filter)
{
    return valuesList(filter, [](QStringView value) { return value.toString(); });
}

QString FilterLine::joinValues(const RuleFilter *filter, QStringView separator)
{
    return valuesList(filter, &FilterLineText::valueText).join(separator);
}

QString FilterLine::valuesLines(const RuleFilter *filter)
{
    if (!filter)
        return {};

    const QStringView text = filter->valuesText.trimmed();
    if (FilterLineText::isValuesLines(text)) {
        return text.toString();
    }

    return joinValues(filter, u"\n");
}
