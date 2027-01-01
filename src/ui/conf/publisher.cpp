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
    Publisher::KnownGroup group;

    const char *signer;
    const char *name;
};

inline constexpr KnownPublisher knownPublisherList[] = {
    { Publisher::KnownWindows, "CN=Microsoft Windows, O=Microsoft Corporation, C=US",
            "Microsoft Windows" },
    { Publisher::KnownWindows, "CN=Microsoft Windows Publisher, O=Microsoft Corporation, C=US",
            "Microsoft Windows Publisher" },
    { Publisher::KnownMicrosoft, "CN=Microsoft Corporation, O=Microsoft Corporation, C=US",
            "Microsoft Corporation" },
};

// The Microsoft Root Certificate Authorities by their years
inline constexpr char microsoftRoot2001[] = "CDD4EEAE6000AC7F40C3802C171E30148030C072";
inline constexpr char microsoftRoot2010[] = "3B1EFD3A66EA28B16697394703A72CA340A05BD5";
inline constexpr char microsoftRoot2011[] = "8F43288AD272F3103B6FB1428485EA3014C0BCFE";

// The roots of the group's certificates: another root's certificate of the same subject
// isn't Microsoft's
QStringList knownGroupRoots(Publisher::KnownGroup group)
{
    QStringList roots = { microsoftRoot2010, microsoftRoot2001 };

    if (group == Publisher::KnownMicrosoft) {
        roots.append(microsoftRoot2011);
    }

    return roots;
}

const KnownPublisher *knownPublisherBySigner(const QString &signer)
{
    for (const KnownPublisher &known : knownPublisherList) {
        if (signer == QLatin1String(known.signer)) {
            return &known;
        }
    }

    return nullptr;
}

Publisher createKnownPublisher(const KnownPublisher &known)
{
    return { .signer = known.signer, .name = known.name, .roots = knownGroupRoots(known.group) };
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
    QVector<Publisher> list;
    for (const KnownPublisher &known : knownPublisherList) {
        list.append(createKnownPublisher(known));
    }

    return list;
}

QVector<Publisher> Publisher::knownPublishers(KnownGroup group)
{
    QVector<Publisher> list;
    for (const KnownPublisher &known : knownPublisherList) {
        if (known.group == group) {
            list.append(createKnownPublisher(known));
        }
    }

    return list;
}

bool Publisher::isKnownSigner(const QString &signer)
{
    return knownPublisherBySigner(signer) != nullptr;
}

QStringList Publisher::knownSignerRoots(const QString &signer)
{
    const KnownPublisher *known = knownPublisherBySigner(signer);

    return known ? knownGroupRoots(known->group) : QStringList();
}
