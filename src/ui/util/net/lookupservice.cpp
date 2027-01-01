#include "lookupservice.h"

#include <QLoggingCategory>

namespace {

const QLoggingCategory LC("lookupService");

// By LookupService::Type
inline constexpr const char *placeholders[] = { "{ip}", "{host}", "{port}" };

QLatin1String typePlaceholder(LookupService::Type type)
{
    return QLatin1String(placeholders[type]);
}

bool isWebUrl(const QString &url)
{
    return url.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)
            || url.startsWith(QLatin1String("http://"), Qt::CaseInsensitive);
}

// TypeNone, when the URL hasn't exactly one of the placeholders
LookupService::Type urlType(const QString &url)
{
    for (const auto type :
            { LookupService::TypeIp, LookupService::TypeHost, LookupService::TypePort }) {
        const QString rest = QString(url).remove(typePlaceholder(type));

        if (rest.size() != url.size()) {
            return rest.contains('{') ? LookupService::TypeNone : type;
        }
    }

    return LookupService::TypeNone;
}

}

QUrl LookupService::valueUrl(const QString &value) const
{
    if (value.isEmpty() || !isValid())
        return {};

    const QString encodedValue = QString::fromLatin1(QUrl::toPercentEncoding(value));

    return QUrl(QString(url).replace(typePlaceholder(type), encodedValue));
}

LookupService LookupService::fromText(const QString &text)
{
    const int sepPos = text.indexOf('|');
    if (sepPos < 0)
        return {};

    const QString name = text.left(sepPos).trimmed();
    const QString url = text.mid(sepPos + 1).trimmed();

    if (name.isEmpty() || !isWebUrl(url))
        return {};

    LookupService service;
    service.type = urlType(url);
    service.name = name;
    service.url = url;

    return service;
}

QList<LookupService> LookupService::fromTexts(const QStringList &texts)
{
    QList<LookupService> services;

    for (const QString &text : texts) {
        const LookupService service = fromText(text);

        if (service.isValid()) {
            services << service;
        } else if (!text.isEmpty()) {
            qCWarning(LC) << "Invalid service:" << text;
        }
    }

    return services;
}
