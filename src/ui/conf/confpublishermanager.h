#ifndef CONFPUBLISHERMANAGER_H
#define CONFPUBLISHERMANAGER_H

#include <QHash>
#include <QObject>
#include <QVector>

#include <util/classhelpers.h>
#include <util/ioc/iocservice.h>

#include "confmanagerbase.h"
#include "publisher.h"

class ConfPublisherManager : public ConfManagerBase, public IocService
{
    Q_OBJECT

public:
    explicit ConfPublisherManager(QObject *parent = nullptr);
    CLASS_DELETE_COPY_MOVE(ConfPublisherManager)

    void setUp() override;

    QVector<Publisher> publishers();
    Publisher publisherById(quint16 publisherId) const;
    // The signer's publisher: its id and roots; none, if unknown
    Publisher publisherBySigner(const QString &signer);

    // The publisher's name, with its O and C, if another known publisher or the file's one, maybe
    // not known yet, has the same name
    QString publisherText(const Publisher &publisher, const Publisher &filePublisher = {});
    QString publisherTextById(quint16 publisherId);

    // The file's publisher is known by other roots: requiring it appends its root
    bool isAnotherRoot(const Publisher &filePublisher);

    // Adds the publisher, if its signer is new, else appends its new roots; fills its id and roots
    virtual bool addPublisher(Publisher &publisher);
    // Sets the publisher's roots, e.g. back
    virtual bool updatePublisherRoots(const Publisher &publisher);
    // Deletes the publisher, if no Program refers to it
    virtual bool deletePublisher(quint16 publisherId);

    // The imported publishers may be cached as unknown, an imported DB may reuse the ids
    void clearCache();

signals:
    // A publisher added, its roots appended or deleted
    void publishersChanged();

private:
    bool savePublisher(Publisher &publisher);
    Publisher selectPublisherBySigner(const QString &signer) const;
    bool insertPublisher(Publisher &publisher);
    bool deleteUnusedPublisher(quint16 publisherId);
    void loadTextsCache();
    void clearTextsCache();

private:
    // All the publishers' ones: a publisher changes the text of another one of the same name
    QHash<quint16, QString> m_textsCache;
    QMultiHash<QString, QString> m_nameSigners; // by the case-folded names

    QHash<QString, Publisher> m_signersCache;
};

#endif // CONFPUBLISHERMANAGER_H
