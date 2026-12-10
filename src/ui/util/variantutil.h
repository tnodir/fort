#ifndef VARIANTUTIL_H
#define VARIANTUTIL_H

#include <QObject>
#include <QVariant>
#include <QVector>

#include <optional>

class VariantUtil
{
public:
    template<typename T>
    static void vectorToList(const QVector<T> &array, QVariantList &list);

    template<typename T>
    static void listToVector(const QVariantList &list, QVector<T> &array);

    // An invalid variant for nullopt
    template<typename T>
    static QVariant fromOptional(const std::optional<T> &v);

    template<typename T>
    static std::optional<T> toOptional(const QVariant &v);

    static QStringList listToStringList(
            const QVariantList &list, Qt::SplitBehavior behavior = Qt::SkipEmptyParts);

    template<typename T>
    inline static void addToList(QList<T> &list, const T &v)
    {
        list.push_back(v); // append() merges the list, does not insert
    }

    // Set the value by the text in the value's type:
    // a boolean by 0, 1, false or true, a number in the type's range
    static bool parseValue(const QString &text, QVariant &value);
    static bool parseBool(const QString &text, QVariant &value);
    static bool parseNumber(const QString &text, QVariant &value);

    // The value's text, a boolean as 0 or 1, a char as a number, a rect as "x,y wxh",
    // a size as "wxh", a point as "x,y"
    static QString toText(const QVariant &value);

    static QVariant userData(QObject *o);
    static void setUserData(QObject *o, const QVariant &v = {});
};

template<typename T>
void VariantUtil::vectorToList(const QVector<T> &array, QVariantList &list)
{
    list.reserve(array.size());

    for (const T v : array) {
        list.append(v);
    }
}

template<typename T>
void VariantUtil::listToVector(const QVariantList &list, QVector<T> &array)
{
    array.reserve(list.size());

    for (const QVariant &v : list) {
        array.append(v.value<T>());
    }
}

template<typename T>
QVariant VariantUtil::fromOptional(const std::optional<T> &v)
{
    return v ? QVariant::fromValue(*v) : QVariant();
}

template<typename T>
std::optional<T> VariantUtil::toOptional(const QVariant &v)
{
    if (!v.isValid())
        return std::nullopt;

    return v.value<T>();
}

#endif // VARIANTUTIL_H
