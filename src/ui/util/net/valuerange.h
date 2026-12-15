#ifndef VALUERANGE_H
#define VALUERANGE_H

#include <QMap>
#include <QObject>
#include <QVector>

#include <functional>

#include <qtcompat.h>
#include <util/util_types.h>

class ConfData;

template<typename T>
struct ValuePair
{
    T from, to;
};

class ValueRange : public QObject
{
    Q_OBJECT

public:
    explicit ValueRange(QObject *parent = nullptr);

    int errorLineNo() const { return m_errorLineNo; }

    QString errorMessage() const { return m_errorMessage; }
    QString errorDetails() const { return m_errorDetails; }
    QString errorLineAndMessageDetails() const;

    virtual bool isEmpty() const = 0;

    virtual bool checkSize() const { return true; }
    virtual int sizeToWrite() const = 0;

    virtual void clear();

    QString toText() const;
    virtual void toList(QStringList &list) const = 0;

    bool fromText(const QString &text);
    virtual bool fromList(const StringViewList &list, bool sort = true) = 0;

    virtual void write(ConfData &confData) const = 0;

protected:
    void setErrorLineNo(int lineNo) { m_errorLineNo = lineNo; }
    void setErrorMessage(const QString &errorMessage) { m_errorMessage = errorMessage; }
    void setErrorDetails(const QString &errorDetails) { m_errorDetails = errorDetails; }

    void appendErrorDetails(const QString &errorDetails);

    using ParseLineFunc = std::function<bool(const QStringView line)>;

    bool parseLines(const StringViewList &list, const ParseLineFunc &parseLine);

    template<typename T>
    struct RangeMap
    {
        void insert(T from, T to);

        int pairSize = 0;
        QMap<T, T> map;
    };

    template<typename T>
    struct FillRangeArraysArgs
    {
        const RangeMap<T> &rangeMap;
        QVector<T> &valuesArray;
        QVector<T> &pairFromArray;
        QVector<T> &pairToArray;
    };

    template<typename T>
    static void fillRangeArrays(const FillRangeArraysArgs<T> &fra);

private:
    int m_errorLineNo = 0;
    QString m_errorMessage;
    QString m_errorDetails;
};

template<typename T>
void ValueRange::RangeMap<T>::insert(T from, T to)
{
    // keep the widest range with the same start
    auto it = map.find(from);
    if (it == map.end()) {
        map.insert(from, to);
    } else if (to > it.value()) {
        it.value() = to;
    }

    if (from != to) {
        ++pairSize;
    }
}

template<typename T>
static void ValueRange::fillRangeArrays(const FillRangeArraysArgs<T> &fra)
{
    const RangeMap<T> &rangeMap = fra.rangeMap;

    if (rangeMap.map.isEmpty())
        return;

    const int mapSize = rangeMap.map.size();
    fra.valuesArray.reserve(mapSize - rangeMap.pairSize);
    fra.pairFromArray.reserve(rangeMap.pairSize);
    fra.pairToArray.reserve(rangeMap.pairSize);

    ValuePair<T> prevPair;
    int prevIndex = -1;

    for (const auto &[from, to] : QtCompat::keyValueRange(rangeMap.map)) {
        const ValuePair<T> v { from, to };

        // try to merge colliding addresses (v.from > prevPair.from, so v.from - 1 can't overflow)
        if (prevIndex >= 0 && v.from - 1 <= prevPair.to) {
            if (v.to > prevPair.to) {
                fra.pairToArray.replace(prevIndex, v.to);

                prevPair.to = v.to;
            }
            // else skip it
        } else if (v.from == v.to) {
            fra.valuesArray.append(v.from);
        } else {
            fra.pairFromArray.append(v.from);
            fra.pairToArray.append(v.to);

            prevPair = v;
            ++prevIndex;
        }
    }
}

#endif // VALUERANGE_H
