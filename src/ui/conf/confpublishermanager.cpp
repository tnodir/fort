#include "confpublishermanager.h"

#include <QLoggingCategory>

#include <algorithm>

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <fortglobal.h>

#include "confappmanager.h"
#include "confmanager.h"

namespace {

const QLoggingCategory LC("confPublisher");

const char *const sqlSelectPublishers = "SELECT publisher_id, signer, name, subject, roots"
                                        "  FROM publisher ORDER BY name, signer;";

const char *const sqlSelectPublisherBySigner =
        "SELECT publisher_id, roots FROM publisher WHERE signer = ?1;";

const char *const sqlSelectPublisherSignerById =
        "SELECT signer FROM publisher WHERE publisher_id = ?1;";

const char *const sqlInsertPublisher = "INSERT INTO publisher(signer, name, subject, roots)"
                                       "  VALUES(?1, ?2, ?3, ?4) RETURNING publisher_id;";

const char *const sqlUpdatePublisherRoots =
        "UPDATE publisher SET roots = ?2 WHERE publisher_id = ?1;";

const char *const sqlDeleteUnusedPublisher =
        "DELETE FROM publisher WHERE publisher_id = ?1"
        "  AND NOT EXISTS(SELECT 1 FROM app WHERE publisher_id = ?1)"
        "  AND NOT EXISTS(SELECT 1 FROM trusted_publisher WHERE publisher_id = ?1);";

const char *const sqlDeleteUnusedPublishers =
        "DELETE FROM publisher"
        "  WHERE NOT EXISTS(SELECT 1 FROM app WHERE publisher_id = publisher.publisher_id)"
        "    AND NOT EXISTS(SELECT 1 FROM trusted_publisher"
        "      WHERE publisher_id = publisher.publisher_id);";

const char *const sqlSelectEnabledTrustedPublisherIds =
        "SELECT publisher_id FROM trusted_publisher WHERE enabled = 1 ORDER BY publisher_id;";

const char *const sqlInsertTrustedPublisher =
        "INSERT INTO trusted_publisher(publisher_id, enabled) VALUES(?1, 1)"
        "  ON CONFLICT(publisher_id) DO UPDATE SET enabled = 1;";

const char *const sqlInsertKnownTrustedPublisher =
        "INSERT INTO trusted_publisher(publisher_id, enabled) VALUES(?1, 0)"
        "  ON CONFLICT(publisher_id) DO NOTHING;";

const char *const sqlUpdateTrustedPublisherEnabled =
        "UPDATE trusted_publisher SET enabled = ?2 WHERE publisher_id = ?1;";

const char *const sqlDeleteTrustedPublisher =
        "DELETE FROM trusted_publisher WHERE publisher_id = ?1;";

}

ConfPublisherManager::ConfPublisherManager(QObject *parent) : ConfManagerBase(parent) { }

void ConfPublisherManager::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();

    connect(confManager, &ConfManager::imported, this, &ConfPublisherManager::clearCache);

    setupKnownPublishers();
}

QVector<Publisher> ConfPublisherManager::publishers()
{
    QVector<Publisher> list;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectPublishers).prepare(stmt))
        return list;

    while (stmt.step() == SqliteStmt::StepRow) {
        Publisher publisher;
        publisher.publisherId = stmt.columnUInt(0);
        publisher.signer = stmt.columnText(1);
        publisher.name = stmt.columnText(2);
        publisher.subject = stmt.columnText(3);
        publisher.setRootsText(stmt.columnText(4));

        list.append(publisher);
    }

    return list;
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

QVector<Publisher> ConfPublisherManager::publishersByText(const QString &text)
{
    QVector<Publisher> list;

    const auto knownPublishers = publishers();

    for (const Publisher &publisher : knownPublishers) {
        if (publisher.signer == text) {
            return { publisher };
        }

        if (publisher.name.compare(text, Qt::CaseInsensitive) == 0) {
            list.append(publisher);
        }
    }

    return list;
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
    // Check the saved signer's roots
    Publisher saved = publisher;
    saved.signer = publisherSignerById(publisher.publisherId);

    if (saved.signer.isEmpty() || !saved.hasRequiredRoots())
        return false;

    m_signersCache.remove(saved.signer);

    if (!executeWrite(sqlUpdatePublisherRoots, { saved.publisherId, saved.rootsText() }))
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

bool ConfPublisherManager::addTrustedPublisher(Publisher &publisher)
{
    beginWriteTransaction();

    bool ok = saveTrustedPublisher(publisher, sqlInsertTrustedPublisher);

    endTransaction(ok);

    if (ok) {
        updateTrustedPublishers();
    }

    return ok;
}

bool ConfPublisherManager::updateTrustedPublisherEnabled(quint16 publisherId, bool enabled)
{
    if (!executeWrite(sqlUpdateTrustedPublisherEnabled, { publisherId, enabled }))
        return false;

    updateTrustedPublishers();

    return true;
}

bool ConfPublisherManager::deleteTrustedPublisher(quint16 publisherId)
{
    if (Publisher::isKnownSigner(publisherSignerById(publisherId)))
        return false;

    beginWriteTransaction();

    bool ok = DbQuery(sqliteDb()).sql(sqlDeleteTrustedPublisher).vars({ publisherId }).executeOk()
            && deleteUnusedPublisher(publisherId);

    endTransaction(ok);

    if (ok) {
        updateTrustedPublishers();
    }

    return ok;
}

bool ConfPublisherManager::walkTrustedPublishers(
        const std::function<walkTrustedPublishersCallback> &func) const
{
    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectEnabledTrustedPublisherIds).prepare(stmt))
        return false;

    while (stmt.step() == SqliteStmt::StepRow) {
        if (!func(stmt.columnUInt(0)))
            return false;
    }

    return true;
}

void ConfPublisherManager::deleteUnusedPublishers()
{
    if (!executeDeleteUnusedPublishers() || sqliteDb()->changes() == 0)
        return;

    clearCache();

    emit publishersChanged();
}

void ConfPublisherManager::clearCache()
{
    clearTextsCache();
    m_signersCache.clear();
}

void ConfPublisherManager::publishersImported()
{
    clearCache();

    // The backup's publishers of the existing Programs
    executeDeleteUnusedPublishers();

    emit publishersChanged();
}

bool ConfPublisherManager::executeDeleteUnusedPublishers()
{
    if (executeWrite(sqlDeleteUnusedPublishers, {}))
        return true;

    qCWarning(LC) << "Delete unused publishers error:" << sqliteDb()->errorMessage();

    return false;
}

void ConfPublisherManager::setupKnownPublishers()
{
    beginWriteTransaction();

    bool ok = true;

    QVector<Publisher> knownPublishers = Publisher::knownPublishers();
    for (Publisher &publisher : knownPublishers) {
        ok = saveTrustedPublisher(publisher, sqlInsertKnownTrustedPublisher);
        if (!ok)
            break;
    }

    endTransaction(ok);

    if (!ok) {
        qCWarning(LC) << "Known publishers error:" << sqliteDb()->errorMessage();
    }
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

bool ConfPublisherManager::saveTrustedPublisher(Publisher &publisher, const char *sqlInsert)
{
    return savePublisher(publisher)
            && DbQuery(sqliteDb()).sql(sqlInsert).vars({ publisher.publisherId }).executeOk();
}

QString ConfPublisherManager::publisherSignerById(quint16 publisherId) const
{
    return DbQuery(sqliteDb())
            .sql(sqlSelectPublisherSignerById)
            .vars({ publisherId })
            .execute()
            .toString();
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

void ConfPublisherManager::updateTrustedPublishers()
{
    Fort::confAppManager()->updateDriverConf();

    emit publishersChanged();
}
