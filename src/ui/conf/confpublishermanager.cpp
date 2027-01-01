#include "confpublishermanager.h"

#include <QLoggingCategory>

#include <algorithm>

#include <sqlite/dbquery.h>
#include <sqlite/dbvar.h>
#include <sqlite/sqlitedb.h>
#include <sqlite/sqlitestmt.h>

#include <fortglobal.h>
#include <manager/envmanager.h>
#include <util/conf/confutil.h>
#include <util/fileutil.h>

#include "app.h"
#include "confappmanager.h"
#include "confappsql.h"
#include "confmanager.h"
#include "firewallconf.h"

namespace {

const QLoggingCategory LC("confPublisher");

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
        "  AND NOT EXISTS(SELECT 1 FROM app WHERE publisher_id = ?1)"
        "  AND NOT EXISTS(SELECT 1 FROM trusted_publisher WHERE publisher_id = ?1);";

const char *const sqlDeleteUnusedPublishers =
        "DELETE FROM publisher"
        "  WHERE NOT EXISTS(SELECT 1 FROM app WHERE publisher_id = publisher.publisher_id)"
        "    AND NOT EXISTS(SELECT 1 FROM trusted_publisher"
        "      WHERE publisher_id = publisher.publisher_id);";

const char *const sqlSelectEnabledTrustedPublisherIds =
        "SELECT publisher_id FROM trusted_publisher WHERE enabled = 1 ORDER BY publisher_id;";

const char *const sqlSelectTrustedPublisherEnabled =
        "SELECT enabled FROM trusted_publisher WHERE publisher_id = ?1;";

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

const char *const sqlDeletePublisherAppAlerts =
        "DELETE FROM app_alert WHERE app_id IN"
        "  (SELECT app_id FROM app"
        "    WHERE publisher_id = ?1 AND trust_publisher = 1 AND is_wildcard = 0);";

const char *const sqlResetPublisherApps = SQL_RESET_TRUST_PUBLISHER " AND publisher_id = ?1;";

const char *const sqlSelectPublisherMasks =
        "SELECT app_id, origin_path FROM app"
        "  WHERE publisher_id IS NOT NULL AND is_wildcard = 1 ORDER BY app_id;";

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

// As the driver logs an unknown program
bool isNewAppLogged(const FirewallConf &conf)
{
    return conf.filterEnabled() && (conf.allowAllNew() || conf.logApp());
}

}

ConfPublisherManager::ConfPublisherManager(QObject *parent) : ConfManagerBase(parent) { }

void ConfPublisherManager::setUp()
{
    auto confManager = Fort::dependency<ConfManager>();

    connect(confManager, &ConfManager::imported, this, &ConfPublisherManager::onImported);

    setupKnownPublishers();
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

quint16 ConfPublisherManager::filePublisherId(const AppFileSnapshot &file)
{
    if (file.signer.isEmpty())
        return 0;

    const Publisher publisher = publisherBySigner(file.signer);

    return publisher.hasRoot(file.signerRoot) ? publisher.publisherId : 0;
}

void ConfPublisherManager::refreshPublisher(Publisher &publisher)
{
    const Publisher saved = publisherBySigner(publisher.signer);
    if (!saved.isValid())
        return;

    publisher.publisherId = saved.publisherId;
    publisher.roots = saved.roots;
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
    saved.signer = publisherById(publisher.publisherId).signer;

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
    if (Publisher::isKnownSigner(publisherById(publisherId).signer))
        return false;

    beginWriteTransaction();

    bool ok = DbQuery(sqliteDb()).sql(sqlDeleteTrustedPublisher).vars({ publisherId }).executeOk()
            && resetPublisherApps(publisherId) && deleteUnusedPublisher(publisherId);

    endTransaction(ok);

    if (ok) {
        emit Fort::confAppManager()->appUpdated();

        updateTrustedPublishers();
    }

    return ok;
}

App ConfPublisherManager::addPublisherApp(const QString &path, quint16 publisherId)
{
    if (!isNewAppLogged(Fort::conf()) || !isPublisherTrusted(publisherId))
        return {};

    // The publisher's narrower mask decides the file itself, another publisher's one blocks it
    // without the trust
    if (!publisherMaskAppIds(path).isEmpty())
        return {};

    App app;
    app.alerted = true;
    app.trustPublisher = true;
    app.checkFileChanges = false; // any version is trusted
    app.publisherId = publisherId;
    app.appOriginPath = FileUtil::realPath(path);
    app.scheduleAction = App::ActionRemove; // default action for alert
    app.setAction(App::ActionAsk); // without the trust

    return Fort::confAppManager()->addApp(app) ? app : App();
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
    if (!executeWrite(sqlDeleteUnusedPublishers, {})) {
        qCWarning(LC) << "Delete unused publishers error:" << sqliteDb()->errorMessage();
        return;
    }

    if (sqliteDb()->changes() == 0)
        return;

    clearCache();

    emit publishersChanged();
}

void ConfPublisherManager::clearCache()
{
    clearTextsCache();
    m_signersCache.clear();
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

// The imported DB may miss the known publishers or their trust's rows
void ConfPublisherManager::onImported()
{
    clearCache();

    setupKnownPublishers();

    emit publishersChanged();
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

bool ConfPublisherManager::isPublisherTrusted(quint16 publisherId) const
{
    return DbQuery(sqliteDb())
            .sql(sqlSelectTrustedPublisherEnabled)
            .vars({ publisherId })
            .execute()
            .toBool();
}

QVector<qint64> ConfPublisherManager::publisherMaskAppIds(const QString &path) const
{
    QVector<qint64> list;

    SqliteStmt stmt;
    if (!DbQuery(sqliteDb()).sql(sqlSelectPublisherMasks).prepare(stmt))
        return list;

    const QString normPath = FileUtil::normalizePath(path);

    while (stmt.step() == SqliteStmt::StepRow) {
        const QString text = Fort::envManager()->expandString(stmt.columnText(1));

        if (ConfUtil::appTextPathMatched(ConfUtil::appTextLines(text), normPath)) {
            list.append(stmt.columnInt64(0));
        }
    }

    return list;
}

// The exact Programs trusted by the publisher are asked, as any other ones: their files' changes
// are checked instead of the publisher, their alerts aren't shown all together
bool ConfPublisherManager::resetPublisherApps(quint16 publisherId)
{
    for (const char *sql : { sqlDeletePublisherAppAlerts, sqlResetPublisherApps }) {
        if (!DbQuery(sqliteDb()).sql(sql).vars({ publisherId }).executeOk())
            return false;
    }

    return true;
}

void ConfPublisherManager::updateTrustedPublishers()
{
    Fort::confAppManager()->updateDriverConf();

    emit publishersChanged();
}
