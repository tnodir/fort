#include "confpublishermanager.h"

#include <algorithm>

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <fortglobal.h>

#include "confmanager.h"

namespace {

#define SELECT_PUBLISHER "SELECT publisher_id, signer, name, subject, roots FROM publisher"

const char *const sqlSelectPublishers = SELECT_PUBLISHER " ORDER BY name, signer;";

const char *const sqlSelectPublisherById = SELECT_PUBLISHER " WHERE publisher_id = ?1;";

const char *const sqlSelectPublisherBySigner =
        "SELECT publisher_id, roots FROM publisher WHERE signer = ?1;";

const char *const sqlInsertPublisher = "INSERT INTO publisher(signer, name, subject, roots)"
                                       "  VALUES(?1, ?2, ?3, ?4) RETURNING publisher_id;";

const char *const sqlUpdatePublisherRoots =
        "UPDATE publisher SET roots = ?2 WHERE publisher_id = ?1;";

const char *const sqlDeleteUnusedPublisher =
        "DELETE FROM publisher WHERE publisher_id = ?1"
        "  AND NOT EXISTS(SELECT 1 FROM app WHERE publisher_id = ?1);";

// By the columns of SELECT_PUBLISHER
Publisher stmtPublisher(const SqliteStmt &stmt)
{
    Publisher publisher;
    publisher.publisherId = stmt.columnUInt(0);
    publisher.signer = stmt.columnText(1);
    publisher.name = stmt.columnText(2);
    publisher.subject = stmt.columnText(3);
    publisher.setRootsText(stmt.columnText(4));

    return publisher;
}

}

ConfPublisherManager::ConfPublisherManager(QObject *parent) : ConfManagerBase(parent) { }

void ConfPublisherManager::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();

    connect(confManager, &ConfManager::imported, this, &ConfPublisherManager::clearCache);
}

QVector<Publisher> ConfPublisherManager::publishers()
{
    QVector<Publisher> list;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectPublishers).prepare(stmt))
        return list;

    while (stmt.step() == SqliteStmt::StepRow) {
        list.append(stmtPublisher(stmt));
    }

    return list;
}

Publisher ConfPublisherManager::publisherById(quint16 publisherId) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectPublisherById).vars({ publisherId }).prepareRow(stmt))
        return {};

    return stmtPublisher(stmt);
}

Publisher ConfPublisherManager::publisherBySigner(const QString &signer)
{
    const auto it = m_signersCache.constFind(signer);
    if (it != m_signersCache.constEnd()) {
        return it.value();
    }

    const Publisher publisher = selectPublisherBySigner(signer);

    m_signersCache.insert(signer, publisher);

    return publisher;
}

QString ConfPublisherManager::publisherText(
        const Publisher &publisher, const Publisher &filePublisher)
{
    loadTextsCache();

    const QStringList signers = m_nameSigners.values(publisher.name.toCaseFolded());

    const bool isAmbiguous = publisher.isSameName(filePublisher)
            || std::any_of(signers.begin(), signers.end(),
                    [&](const QString &signer) { return signer != publisher.signer; });

    return isAmbiguous ? publisher.nameWithOrg() : publisher.name;
}

QString ConfPublisherManager::publisherTextById(quint16 publisherId)
{
    if (publisherId == 0)
        return {};

    loadTextsCache();

    return m_textsCache.value(publisherId);
}

bool ConfPublisherManager::isAnotherRoot(const Publisher &filePublisher)
{
    const Publisher publisher = publisherBySigner(filePublisher.signer);

    return publisher.isValid() && !publisher.hasRoots(filePublisher.roots);
}

bool ConfPublisherManager::addPublisher(Publisher &publisher)
{
    beginWriteTransaction();

    bool ok = savePublisher(publisher);

    endTransaction(ok);

    if (ok) {
        emit publishersChanged();
    }

    return ok;
}

bool ConfPublisherManager::updatePublisherRoots(const Publisher &publisher)
{
    m_signersCache.remove(publisher.signer);

    if (!executeWrite(sqlUpdatePublisherRoots, { publisher.publisherId, publisher.rootsText() }))
        return false;

    emit publishersChanged();

    return true;
}

bool ConfPublisherManager::deletePublisher(quint16 publisherId)
{
    if (!deleteUnusedPublisher(publisherId))
        return false;

    if (sqliteDb()->changes() != 0) {
        emit publishersChanged();
    }

    return true;
}

void ConfPublisherManager::clearCache()
{
    clearTextsCache();
    m_signersCache.clear();
}

bool ConfPublisherManager::savePublisher(Publisher &publisher)
{
    if (!publisher.isPinned())
        return false;

    m_signersCache.remove(publisher.signer);

    // Not by an upsert: it takes the AUTOINCREMENT's next id for an existing signer too
    Publisher saved = selectPublisherBySigner(publisher.signer);
    if (!saved.isValid()) {
        return insertPublisher(publisher);
    }

    publisher.publisherId = saved.publisherId;

    // An existing signer's publisher takes the new roots
    const bool rootsAdded = saved.addRoots(publisher.roots);

    publisher.roots = saved.roots;

    if (!rootsAdded)
        return true;

    return DbQuery(sqliteDb())
            .sql(sqlUpdatePublisherRoots)
            .vars({ publisher.publisherId, publisher.rootsText() })
            .executeOk();
}

Publisher ConfPublisherManager::selectPublisherBySigner(const QString &signer) const
{
    Publisher publisher;

    SqliteStmt stmt;
    if (DbQuery(sqliteDb()).sql(sqlSelectPublisherBySigner).vars({ signer }).prepareRow(stmt)) {
        publisher.publisherId = stmt.columnUInt(0);
        publisher.signer = signer;
        publisher.setRootsText(stmt.columnText(1));
    }

    return publisher;
}

bool ConfPublisherManager::insertPublisher(Publisher &publisher)
{
    const QVariantList vars = {
        publisher.signer,
        publisher.name,
        DbVar::nullable(publisher.subject),
        publisher.rootsText(),
    };

    clearTextsCache();

    publisher.publisherId =
            DbQuery(sqliteDb()).sql(sqlInsertPublisher).vars(vars).execute().toUInt();

    return publisher.isValid();
}

bool ConfPublisherManager::deleteUnusedPublisher(quint16 publisherId)
{
    m_signersCache.removeIf([&](QHash<QString, Publisher>::iterator it) {
        return it.value().publisherId == publisherId;
    });
    clearTextsCache();

    return DbQuery(sqliteDb()).sql(sqlDeleteUnusedPublisher).vars({ publisherId }).executeOk();
}

void ConfPublisherManager::loadTextsCache()
{
    if (!m_nameSigners.isEmpty())
        return;

    const auto knownPublishers = publishers();

    for (const Publisher &publisher : knownPublishers) {
        m_nameSigners.insert(publisher.name.toCaseFolded(), publisher.signer);
    }

    for (const Publisher &publisher : knownPublishers) {
        m_textsCache.insert(publisher.publisherId, publisherText(publisher));
    }
}

void ConfPublisherManager::clearTextsCache()
{
    m_textsCache.clear();
    m_nameSigners.clear();
}
