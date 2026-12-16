#ifndef PUBLISHER_H
#define PUBLISHER_H

#include <QString>

class Publisher
{
public:
    bool isValid() const { return publisherId != 0; }

    // Not added to the DB yet
    bool isNew() const { return publisherId == 0 && !signer.isEmpty(); }

    // The file isn't covered by the publishers' Programs without a path: a tool running others'
    // code, by its name
    static bool isExcludedFile(const QString &filePath);

public:
    quint16 publisherId = 0; // 0 - none

    QString signer; // the signing certificate's subject: CN, O, C
    QString name;
    QString subject; // the full subject, for display
};

#endif // PUBLISHER_H
