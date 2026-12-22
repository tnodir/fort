#include "jsonutil.h"

#include <QJsonDocument>

#include <util/fileutil.h>

namespace {

QVariant jsonValue(const QVariant &value);

// Of a list or a map
template<class Container>
Container jsonValues(Container values)
{
    for (QVariant &value : values) {
        value = jsonValue(value);
    }

    return values;
}

// Qt 6.1 makes strings of the 1-byte integers
QVariant jsonValue(const QVariant &value)
{
    switch (value.metaType().id()) {
    case QMetaType::Char:
    case QMetaType::SChar:
    case QMetaType::UChar:
        return value.toInt();
    case QMetaType::QVariantList:
        return jsonValues(value.toList());
    case QMetaType::QVariantMap:
        return jsonValues(value.toMap());
    default:
        return value;
    }
}

// The non-ASCII characters are only in the JSON's strings
QString escapedNonAscii(const QString &text)
{
    QString result;
    result.reserve(text.size());

    for (const QChar c : text) {
        if (c.unicode() < 0x80) {
            result += c;
        } else {
            result += QString("\\u%1").arg(uint(c.unicode()), 4, 16, QChar('0'));
        }
    }

    return result;
}

}

QVariant JsonUtil::jsonToVariant(const QByteArray &data, QString &errorString)
{
    QJsonParseError jsonParseError {};
    const QJsonDocument jsonDoc = QJsonDocument::fromJson(data, &jsonParseError);
    if (jsonParseError.error != QJsonParseError::NoError) {
        errorString = jsonParseError.errorString();
        return QVariant();
    }

    return jsonDoc.toVariant();
}

QVariant JsonUtil::fileToVariant(const QString &filePath, QString &errorString)
{
    // A missing file's empty data is a parse error too
    return jsonToVariant(FileUtil::readFileData(filePath), errorString);
}

QString JsonUtil::variantToJsonText(const QVariant &value)
{
    const QJsonDocument jsonDoc = QJsonDocument::fromVariant(jsonValue(value));

    return escapedNonAscii(QString::fromUtf8(jsonDoc.toJson(QJsonDocument::Compact)));
}
