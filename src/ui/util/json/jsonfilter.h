#ifndef JSONFILTER_H
#define JSONFILTER_H

#include <QList>
#include <QStringList>

class QJsonDocument;

struct JsonFilterCondition
{
    QString key;
    QString valuePattern; // in lower case
};

struct JsonFilterStep
{
    bool isEmpty() const { return key.isEmpty() && conditions.isEmpty(); }
    bool isAnyKey() const { return conditions.isEmpty() && key == "*"; }

    QString key;
    QList<JsonFilterCondition> conditions;
};

using JsonFilterPath = QList<JsonFilterStep>;

// Selects a JSON document's strings by the paths separated by commas, e.g.
// "prefixes[service=EC2][region=eu-*].ip_prefix, ipv6_prefixes.ipv6_prefix":
// - a path's keys are separated by dots, the "*" key is any key;
// - a key applies to each item of an array;
// - the [key=value] conditions select the objects, the value is a case-insensitive wildcard;
// - the strings of a selected array or object are taken at any depth;
// - an empty filter or the "*" path takes all strings.
class JsonFilter
{
public:
    bool parse(const QString &text);

    QStringList select(const QJsonDocument &doc) const;

private:
    QList<JsonFilterPath> m_paths;
};

#endif // JSONFILTER_H
