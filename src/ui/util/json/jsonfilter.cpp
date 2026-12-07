#include "jsonfilter.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

#include <driver/drivercommon.h>

namespace {

class JsonFilterParser
{
public:
    explicit JsonFilterParser(QStringView text) : m_text(text) { }

    bool parsePaths(QList<JsonFilterPath> &paths);

private:
    bool parsePath(JsonFilterPath &path);
    bool parseStep(JsonFilterStep &step);
    bool parseCondition(JsonFilterCondition &cond);

    bool atEnd() const { return m_pos >= m_text.size(); }

    void skipSpaces();
    bool skipChar(QChar c);

    QStringView readUntil(QStringView stopChars);

private:
    qsizetype m_pos = 0;

    QStringView m_text;
};

bool JsonFilterParser::parsePaths(QList<JsonFilterPath> &paths)
{
    do {
        JsonFilterPath path;
        if (!parsePath(path))
            return false;

        if (!path.isEmpty()) {
            paths.append(path);
        }
    } while (skipChar(u','));

    skipSpaces();

    return atEnd();
}

// An empty path is skipped, an empty step of a path is an error
bool JsonFilterParser::parsePath(JsonFilterPath &path)
{
    do {
        JsonFilterStep step;
        if (!parseStep(step))
            return false;

        path.append(step);
    } while (skipChar(u'.'));

    if (path.size() == 1 && path.first().isEmpty()) {
        path.clear();
        return true;
    }

    return std::none_of(path.cbegin(), path.cend(), [](const auto &s) { return s.isEmpty(); });
}

bool JsonFilterParser::parseStep(JsonFilterStep &step)
{
    step.key = readUntil(u".,[]=").trimmed().toString();

    while (skipChar(u'[')) {
        JsonFilterCondition cond;
        if (!parseCondition(cond))
            return false;

        step.conditions.append(cond);
    }

    return true;
}

bool JsonFilterParser::parseCondition(JsonFilterCondition &cond)
{
    cond.key = readUntil(u"=]").trimmed().toString();

    if (cond.key.isEmpty() || !skipChar(u'='))
        return false;

    cond.valuePattern = readUntil(u"]").trimmed().toString().toLower();

    return skipChar(u']');
}

void JsonFilterParser::skipSpaces()
{
    while (!atEnd() && m_text.at(m_pos).isSpace()) {
        ++m_pos;
    }
}

bool JsonFilterParser::skipChar(QChar c)
{
    skipSpaces();

    if (atEnd() || m_text.at(m_pos) != c)
        return false;

    ++m_pos;
    return true;
}

QStringView JsonFilterParser::readUntil(QStringView stopChars)
{
    const qsizetype start = m_pos;

    while (!atEnd() && !stopChars.contains(m_text.at(m_pos))) {
        ++m_pos;
    }

    return m_text.mid(start, m_pos - start);
}

bool isAllPath(const JsonFilterPath &path)
{
    return path.size() == 1 && path.first().isAnyKey();
}

void collectStrings(const QJsonValue &v, QStringList &list)
{
    if (v.isString()) {
        list.append(v.toString());
        return;
    }

    if (v.isArray()) {
        const QJsonArray arr = v.toArray();
        for (const auto &item : arr) {
            collectStrings(item, list);
        }
        return;
    }

    const QJsonObject obj = v.toObject();
    for (const auto &child : obj) {
        collectStrings(child, list);
    }
}

bool matchCondition(const QJsonObject &obj, const JsonFilterCondition &cond)
{
    const QJsonValue v = obj.value(cond.key);
    const QString text = v.toVariant().toString();

    return DriverCommon::wildMatch(cond.valuePattern, text.toLower());
}

bool matchConditions(const QJsonValue &v, const QList<JsonFilterCondition> &conditions)
{
    if (!v.isObject())
        return false;

    const QJsonObject obj = v.toObject();

    return std::all_of(conditions.cbegin(), conditions.cend(),
            [&](const JsonFilterCondition &cond) { return matchCondition(obj, cond); });
}

class JsonPathSelector
{
public:
    explicit JsonPathSelector(const JsonFilterPath &path, QStringList &list) :
        m_path(path), m_list(list)
    {
    }

    void selectValue(const QJsonValue &v, int stepIndex);

private:
    void selectObjectKey(const QJsonObject &obj, int stepIndex);
    void selectChild(const QJsonValue &child, int stepIndex);

private:
    const JsonFilterPath &m_path;
    QStringList &m_list;
};

void JsonPathSelector::selectValue(const QJsonValue &v, int stepIndex)
{
    if (stepIndex >= m_path.size()) {
        collectStrings(v, m_list);
        return;
    }

    if (v.isArray()) {
        const QJsonArray arr = v.toArray();
        for (const auto &item : arr) {
            selectValue(item, stepIndex);
        }
        return;
    }

    if (m_path[stepIndex].key.isEmpty()) {
        selectChild(v, stepIndex);
        return;
    }

    if (v.isObject()) {
        selectObjectKey(v.toObject(), stepIndex);
    }
}

void JsonPathSelector::selectObjectKey(const QJsonObject &obj, int stepIndex)
{
    const QString &key = m_path[stepIndex].key;

    if (key == "*") {
        for (const auto &child : obj) {
            selectChild(child, stepIndex);
        }
        return;
    }

    const auto it = obj.constFind(key);
    if (it != obj.constEnd()) {
        selectChild(it.value(), stepIndex);
    }
}

// The conditions select the objects of an array
void JsonPathSelector::selectChild(const QJsonValue &child, int stepIndex)
{
    const auto &conditions = m_path[stepIndex].conditions;

    if (conditions.isEmpty()) {
        selectValue(child, stepIndex + 1);
        return;
    }

    if (child.isArray()) {
        const QJsonArray arr = child.toArray();
        for (const auto &item : arr) {
            selectChild(item, stepIndex);
        }
        return;
    }

    if (matchConditions(child, conditions)) {
        selectValue(child, stepIndex + 1);
    }
}

}

bool JsonFilter::parse(const QString &text)
{
    QList<JsonFilterPath> paths;

    if (!JsonFilterParser(text).parsePaths(paths))
        return false;

    // The "*" path takes all strings, of a root array too
    if (std::any_of(paths.cbegin(), paths.cend(), isAllPath)) {
        paths.clear();
    }

    m_paths = paths;

    return true;
}

QStringList JsonFilter::select(const QJsonDocument &doc) const
{
    const QJsonValue root = doc.isArray() ? QJsonValue(doc.array()) : QJsonValue(doc.object());

    QStringList list;

    if (m_paths.isEmpty()) {
        collectStrings(root, list);
        return list;
    }

    for (const auto &path : m_paths) {
        JsonPathSelector(path, list).selectValue(root, 0);
    }

    return list;
}
