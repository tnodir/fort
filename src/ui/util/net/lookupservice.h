#ifndef LOOKUPSERVICE_H
#define LOOKUPSERVICE_H

#include <QList>
#include <QString>
#include <QUrl>

// A web service giving the details of a connection's value, opened in the browser
class LookupService
{
public:
    enum Type : qint8 { TypeNone = -1, TypeIp = 0, TypeHost, TypePort };

    bool isValid() const { return type != TypeNone; }

    // Empty for an empty value
    QUrl valueUrl(const QString &value) const;

    // The text is "<name>|<URL>"
    static LookupService fromText(const QString &text);

    // Skips the invalid ones
    static QList<LookupService> fromTexts(const QStringList &texts);

    Type type = TypeNone; // by the URL's placeholder: "{ip}", "{host}" or "{port}"

    QString name;
    QString url;
};

#endif // LOOKUPSERVICE_H
