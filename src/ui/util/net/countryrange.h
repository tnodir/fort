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

    // The FORT_COUNTRY_CODE()'s text, empty for 0
    static QString codeText(quint16 code);
    static QString countryName(quint16 code);
    // The flag icon's path, empty for 0
    static QString countryIconPath(quint16 code);

protected:
    TextRange::ParseError parseText(const QString &text) override;

private:
    QVector<quint16> m_codes;
};

#endif // COUNTRYRANGE_H
