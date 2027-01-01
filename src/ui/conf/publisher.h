#ifndef PUBLISHER_H
#define PUBLISHER_H

#include <QStringList>
#include <QVector>

class Publisher
{
public:
    enum KnownGroup : qint8 {
        KnownWindows = 0, // the Windows files
        KnownMicrosoft, // Microsoft's other programs, e.g. Edge and Office
    };

    bool isValid() const { return publisherId != 0; }

    // Not added to the DB yet
    bool isNew() const { return publisherId == 0 && !signer.isEmpty(); }

    // Another signer's publisher of the same name (CN), case-insensitive
    bool isSameName(const Publisher &other) const;

    // The name with the signer's O and C: "Name (Org, US)"
    QString nameWithOrg() const;

    // The file isn't covered by the trusted publishers: a tool running others' code or
    // transferring files, by its name
    static bool isExcludedFile(const QString &filePath);

    // Has a root: else no file is the publisher's
    bool isPinned() const;

    // The signer's certificate chains to one of the publisher's roots
    bool hasRoot(const QString &root) const { return roots.contains(root); }
    bool hasRoots(const QStringList &otherRoots) const;

    // Appends the missing roots: returns true, if any is appended
    bool addRoots(const QStringList &newRoots);
    void removeRoots(const QStringList &oldRoots);

    // Not a built-in root of a known publisher, nor the last one
    bool isRootRemovable(const QString &root) const;
    // Has a root and, if it's a known publisher, its built-in ones
    bool hasRequiredRoots() const;

    QString rootsText() const { return roots.join(','); }
    void setRootsText(const QString &text);

    // The root's SHA-1 thumbprint as listed in the roots: upper hex
    static QString rootText(const QByteArray &rootThumbprint);

    // The publishers known by the code: pinned to the Microsoft roots
    static QVector<Publisher> knownPublishers();
    static QVector<Publisher> knownPublishers(KnownGroup group);
    static bool isKnownSigner(const QString &signer);
    // The built-in roots; empty, if the signer isn't known
    static QStringList knownSignerRoots(const QString &signer);

public:
    quint16 publisherId = 0; // 0 - none

    QString signer; // the signing certificate's subject: CN, O, C
    QString name;
    QString subject; // the full subject, for display
    QStringList roots; // the allowed chain roots: another root's certificate isn't the publisher's
};

#endif // PUBLISHER_H
