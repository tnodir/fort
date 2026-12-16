#include "publisher.h"

#include <QRegularExpression>

#include <algorithm>

#include <util/fileutil.h>
#include <util/stringutil.h>

namespace {

// The tools running others' code (LOLBins)
inline constexpr const char *excludedFileNames[] = { "bitsadmin.exe", "certreq.exe", "certutil.exe",
    "cscript.exe", "curl.exe", "finger.exe", "ftp.exe", "installutil.exe", "msbuild.exe",
    "msiexec.exe", "mshta.exe", "powershell.exe", "pwsh.exe", "regsvr32.exe", "rundll32.exe",
    "scp.exe", "sftp.exe", "ssh.exe", "tftp.exe", "wmic.exe", "wscript.exe" };

struct KnownPublisher
{
    const char *signer;
    const char *name;
};

inline constexpr KnownPublisher knownPublisherList[] = {
    { "CN=Microsoft Windows, O=Microsoft Corporation, C=US", "Microsoft Windows" },
    { "CN=Microsoft Windows Publisher, O=Microsoft Corporation, C=US",
            "Microsoft Windows Publisher" },
};

// The roots of the Windows files' certificates: another root's certificate of the same subject
// isn't Microsoft's
inline constexpr const char *microsoftRoots[] = {
    "3B1EFD3A66EA28B16697394703A72CA340A05BD5", // Microsoft Root Certificate Authority 2010
    "CDD4EEAE6000AC7F40C3802C171E30148030C072", // Microsoft Root Certificate Authority (2001)
};

QStringList microsoftRootList()
{
    QStringList roots;
    for (const char *root : microsoftRoots) {
        roots.append(QLatin1String(root));
    }

    return roots;
}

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

bool Publisher::isExcludedFile(const QString &filePath)
{
    const QString fileName = FileUtil::fileName(filePath);

    for (const char *name : excludedFileNames) {
        if (fileName.compare(QLatin1String(name), Qt::CaseInsensitive) == 0)
            return true;
    }

    return false;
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

void Publisher::removeRoots(const QStringList &oldRoots)
{
    roots.removeIf([&](const QString &root) { return oldRoots.contains(root); });
}

bool Publisher::isRootRemovable(const QString &root) const
{
    return roots.size() > 1 && !knownSignerRoots(signer).contains(root);
}

bool Publisher::hasRequiredRoots() const
{
    return isPinned() && hasRoots(knownSignerRoots(signer));
}

void Publisher::setRootsText(const QString &text)
{
    roots = text.split(',', Qt::SkipEmptyParts);
}

QString Publisher::rootText(const QByteArray &rootThumbprint)
{
    return QString::fromLatin1(rootThumbprint.toHex().toUpper());
}

QVector<Publisher> Publisher::knownPublishers()
{
    const QStringList roots = microsoftRootList();

    QVector<Publisher> list;
    for (const KnownPublisher &known : knownPublisherList) {
        list.append({ .signer = known.signer, .name = known.name, .roots = roots });
    }

    return list;
}

bool Publisher::isKnownSigner(const QString &signer)
{
    for (const KnownPublisher &known : knownPublisherList) {
        if (signer == QLatin1String(known.signer))
            return true;
    }

    return false;
}

QStringList Publisher::knownSignerRoots(const QString &signer)
{
    return isKnownSigner(signer) ? microsoftRootList() : QStringList();
}
