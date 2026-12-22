#ifndef JSONUTIL_H
#define JSONUTIL_H

#include <QObject>
#include <QVariant>

class JsonUtil
{
public:
    static QVariant jsonToVariant(const QByteArray &data, QString &errorString);
    static QVariant fileToVariant(const QString &filePath, QString &errorString);

    // A compact JSON of the map or the list, its non-ASCII characters as \uXXXX
    static QString variantToJsonText(const QVariant &value);
};

#endif // JSONUTIL_H
