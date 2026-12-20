#include "publisher.h"

#include <QRegularExpression>

#include <algorithm>

#include <util/stringutil.h>

namespace {

// The signer's values except the CN, e.g. of CN=Name, O="Org, Inc.", C=US: "Org, Inc., US"
QString signerOrgText(const QString &signer)
{
    static const QRegularExpression rdnRegExp("(\\w+)=(\"(?:[^\"]|\"\")*\"|[^,]*)(?:, |$)");

    QStringList values;

    auto it = rdnRegExp.globalMatch(signer);
    while (it.hasNext()) {
        const auto match = it.next();
        if (match.capturedView(1) == QLatin1String("CN"))
            continue;

        QString value = match.captured(2);
        if (value.startsWith('"')) {
            value = value.mid(1, value.size() - 2).replace("\"\"", "\"");
        }

        values.append(value);
    }

    return values.join(", ");
}

}

bool Publisher::isSameName(const Publisher &other) const
{
    return signer != other.signer && name.compare(other.name, Qt::CaseInsensitive) == 0;
}

QString Publisher::nameWithOrg() const
{
    return StringUtil::textWithDetails(name, signerOrgText(signer));
}

bool Publisher::isPinned() const
{
    return std::any_of(
            roots.begin(), roots.end(), [](const QString &root) { return !root.isEmpty(); });
}

bool Publisher::hasRoots(const QStringList &otherRoots) const
{
    return std::all_of(otherRoots.begin(), otherRoots.end(),
            [&](const QString &root) { return roots.contains(root); });
}

bool Publisher::addRoots(const QStringList &newRoots)
{
    const int count = roots.size();

    for (const QString &root : newRoots) {
        if (!(root.isEmpty() || roots.contains(root))) {
            roots.append(root);
        }
    }

    return roots.size() != count;
}

void Publisher::setRootsText(const QString &text)
{
    roots = text.split(',', Qt::SkipEmptyParts);
}

QString Publisher::rootText(const QByteArray &rootThumbprint)
{
    return QString::fromLatin1(rootThumbprint.toHex().toUpper());
}
