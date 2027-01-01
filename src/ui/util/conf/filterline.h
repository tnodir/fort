#ifndef FILTERLINE_H
#define FILTERLINE_H

#include <QStringList>
#include <QVector>

#include "filterlinetext.h"
#include "ruletextparser.h"

// A rule text line of filters by their types (FORT_RULE_FILTER_TYPE_*), parsed by RuleTextParser
class FilterLine
{
public:
    explicit FilterLine(const QString &text = {});
    explicit FilterLine(const FilterLineText &text);

    bool parse();

    // Several lines of filters can't be shown by the types
    bool isSingleLine() const;

    const RuleFilter *filter(qint8 type) const; // nullptr - no filter

    // The single line's filter not given by its type: a nested list, e.g. "tcp(80)" or the type's
    // repeated one; nullptr - no such filter
    const RuleFilter *extraFilter() const;

    static QStringList values(const RuleFilter *filter);

    // The values as written in the text, quoted if needed, e.g. "80, 443"
    static QString joinValues(const RuleFilter *filter, QStringView separator);

    // The values' lines as written, with their comments; one line's values are a value per line
    static QString valuesLines(const RuleFilter *filter);

private:
    void addFilterIndex(int index);

    const RuleFilter *filterAt(int index) const;

private:
    FilterLineText m_text;

    RuleTextParser m_parser;

    int m_extraFilterIndex = -1;

    QVector<int> m_filterIndexes; // by the type, -1 - no filter
};

#endif // FILTERLINE_H
