#ifndef CONFPUBLISHERMANAGER_H
#define CONFPUBLISHERMANAGER_H

#include <QHash>
#include <QObject>
#include <QVector>

#include <util/classhelpers.h>
#include <util/conf/confappswalker.h>
#include <util/ioc/iocservice.h>

#include "confmanagerbase.h"
#include "publisher.h"

struct AppFileSnapshot;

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
    // The file's publisher: another root's certificate of its signer isn't the publisher's
    quint16 filePublisherId(const AppFileSnapshot &file);
    // Sets the publisher's current id and roots; a deleted one is kept to be added again
    void refreshPublisher(Publisher &publisher);

    // The publishers of the full signer, else of the name (CN), case-insensitive
    QVector<Publisher> publishersByText(const QString &text);

    // The publisher's name, with its O and C, if another known publisher or the file's one, maybe
    // not known yet, has the same name
    QString publisherText(const Publisher &publisher, const Publisher &filePublisher = {});
    QString publisherTextById(quint16 publisherId);

    // The file's publisher is known by other roots: trusting or requiring it appends its root
    bool isAnotherRoot(const Publisher &filePublisher);

    // Adds the publisher, if its signer is new, else appends its new roots; fills its id and roots
    virtual bool addPublisher(Publisher &publisher);
    // Sets the publisher's roots, e.g. back: not without a root or a known publisher's built-in one
    virtual bool updatePublisherRoots(const Publisher &publisher);
    // Deletes the publisher, if no Program or trust refers to it
    virtual bool deletePublisher(quint16 publisherId);

    // Adds the publisher as addPublisher() and trusts it
    virtual bool addTrustedPublisher(Publisher &publisher);
    // The disabled publisher's Programs (App::trustPublisher) are asked by the driver
    virtual bool updateTrustedPublisherEnabled(quint16 publisherId, bool enabled);
    // Its exact Programs are asked without it, its masks still require it; a known publisher can't
    // be deleted, only disabled
    virtual bool deleteTrustedPublisher(quint16 publisherId);

    // Adds the trusted publisher's file as its Program, asked without the trust, if the new
    // programs are logged; invalid, if not added
    App addPublisherApp(const QString &path, quint16 publisherId);

    // The publisher's trust is enabled
    bool isPublisherTrusted(quint16 publisherId) const;

    // The Programs with a publisher, whose masks list the path
    QVector<qint64> publisherMaskAppIds(const QString &path) const;

    bool walkTrustedPublishers(const std::function<walkTrustedPublishersCallback> &func) const;

    // Deletes the publishers, to which no Program or trust refers
    void deleteUnusedPublishers();

    // The imported publishers may be cached as unknown, an imported DB may reuse the ids
    void clearCache();

signals:
    // A publisher added, its roots appended or deleted, a trust changed
    void publishersChanged();

protected:
    // The missing known publishers are added disabled, the existing ones take their roots
    virtual void setupKnownPublishers();

private:
    void onImported();

    bool savePublisher(Publisher &publisher);
    Publisher selectPublisherBySigner(const QString &signer) const;
    bool insertPublisher(Publisher &publisher);
    bool deleteUnusedPublisher(quint16 publisherId);
    bool saveTrustedPublisher(Publisher &publisher, const char *sqlInsert);

    void loadTextsCache();
    void clearTextsCache();

    bool resetPublisherApps(quint16 publisherId);

    void updateTrustedPublishers();

private:
    // All the publishers' ones: a publisher changes the text of another one of the same name
    QHash<quint16, QString> m_textsCache;
    QMultiHash<QString, QString> m_nameSigners; // by the case-folded names

    QHash<QString, Publisher> m_signersCache;
};

#endif // CONFPUBLISHERMANAGER_H
