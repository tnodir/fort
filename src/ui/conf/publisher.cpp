#include "publisher.h"

#include <algorithm>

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
