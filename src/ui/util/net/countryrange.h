#ifndef COUNTRYRANGE_H
#define COUNTRYRANGE_H

#include <QObject>
#include <QVector>

#include "textrange.h"

class CountryRange : public TextRange
{
    Q_OBJECT

public:
    explicit CountryRange(QObject *parent = nullptr);

    // Sorted FORT_COUNTRY_CODE()s of the ISO 3166-1 alpha-2 codes
    const QVector<quint16> &codes() const { return m_codes; }

    bool isEmpty() const override;

    int sizeToWrite() const override;

    void clear() override;

    void toList(QStringList &list) const override;

    void write(ConfData &confData) const override;

protected:
    TextRange::ParseError parseText(const QString &text) override;

private:
    QVector<quint16> m_codes;
};

#endif // COUNTRYRANGE_H
