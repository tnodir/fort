#ifndef PATHRANGE_H
#define PATHRANGE_H

#include <QObject>
#include <QStringList>
#include <QVector>

#include "valuerange.h"

struct PathRangeEntry
{
    quint8 type = 0; // FORT_RULE_FILTER_PATH_TYPE
    QString path; // without the Programs' "^" or the prefix's "**"
};

class PathRange : public ValueRange
{
    Q_OBJECT

public:
    explicit PathRange(QObject *parent = nullptr);

    // The process's paths, normalized and parsed as the Programs' ones
    const QVector<PathRangeEntry> &entries() const { return m_entries; }

    bool isEmpty() const override;

    bool checkSize() const override;
    int sizeToWrite() const override;

    void clear() override;

    void toList(QStringList &list) const override;
    bool fromList(const StringViewList &list, bool sort = true) override;

    void write(ConfData &confData) const override;

private:
    void addPath(const QStringView line);

private:
    int m_pathLenMax = 0;
    int m_entriesSize = 0;

    QVector<PathRangeEntry> m_entries;
};

#endif // PATHRANGE_H
