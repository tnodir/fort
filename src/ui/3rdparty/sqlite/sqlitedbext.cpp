#include "sqlitedbext.h"

#include <QHash>
#include <QLoggingCategory>
#include <QRegularExpression>

#include <sqlite.h>

#include "sqlitedb.h"

namespace {

const QLoggingCategory LC("dbExt");

QString valueTextUtf8(sqlite3_value *value)
{
    const unsigned char *textUtf8 = sqlite3_value_text(value);
    return QString::fromUtf8(textUtf8);
}

struct ExtFunction
{
    const char *name;
    int argCount;
    void (*func)(sqlite3_context *ctx, int argc, sqlite3_value **argv);
    void (*deleteUserData)(void *) = nullptr;
};

bool createFunction(sqlite3 *db, const ExtFunction &ext, void *userData = nullptr)
{
    // The user data are deleted on a failure too
    return sqlite3_create_function_v2(db, ext.name, ext.argCount,
                   /*eTextRep=*/(SQLITE_DETERMINISTIC | SQLITE_UTF8), userData, ext.func,
                   /*xStep=*/nullptr, /*xFinal=*/nullptr, ext.deleteUserData)
            == SQLITE_OK;
}

void extLower(sqlite3_context *ctx, int argc, sqlite3_value **argv)
{
    Q_ASSERT(argc == 1);

    const auto textLower = valueTextUtf8(argv[0]).toLower();
    const auto result = textLower.toUtf8();

    sqlite3_result_text(ctx, result.data(), result.size(), SQLITE_TRANSIENT);
}

void deleteRegexp(void *re)
{
    delete static_cast<QRegularExpression *>(re);
}

void extRegexp(sqlite3_context *ctx, int argc, sqlite3_value **argv)
{
    Q_ASSERT(argc == 2);

    // Compiled once by a statement, for its constant pattern
    auto re = static_cast<QRegularExpression *>(sqlite3_get_auxdata(ctx, 0));
    const bool isCached = (re != nullptr);

    if (!isCached) {
        re = new QRegularExpression(
                valueTextUtf8(argv[0]), QRegularExpression::CaseInsensitiveOption);
    }

    const auto match = re->match(valueTextUtf8(argv[1]));

    sqlite3_result_int(ctx, match.hasMatch());

    // It may be deleted at once
    if (!isCached) {
        sqlite3_set_auxdata(ctx, 0, re, &deleteRegexp);
    }
}

using IdOrders = QHash<qint64, int>;

void deleteIdOrders(void *idOrders)
{
    delete static_cast<IdOrders *>(idOrders);
}

void extIdOrder(sqlite3_context *ctx, int argc, sqlite3_value **argv)
{
    Q_ASSERT(argc == 1);

    const auto idOrders = static_cast<const IdOrders *>(sqlite3_user_data(ctx));
    const auto it = idOrders->constFind(sqlite3_value_int64(argv[0]));

    if (it != idOrders->constEnd()) {
        sqlite3_result_int(ctx, *it);
    } else {
        sqlite3_result_null(ctx);
    }
}
}

void SqliteDbExt::registerExtensions(SqliteDb *sqliteDb)
{
    struct sqlite3 *db = sqliteDb->db();

    createFunction(db, { .name = "LOWER", .argCount = 1, .func = &extLower });
    createFunction(db, { .name = "REGEXP", .argCount = 2, .func = &extRegexp });
}

bool SqliteDbExt::setIdOrderFunction(
        SqliteDb *sqliteDb, const char *name, const QVector<qint64> &sortedIds)
{
    auto idOrders = new IdOrders();
    for (const qint64 id : sortedIds) {
        idOrders->insert(id, idOrders->size());
    }

    const ExtFunction ext = {
        .name = name,
        .argCount = 1,
        .func = &extIdOrder,
        .deleteUserData = &deleteIdOrders,
    };

    return createFunction(sqliteDb->db(), ext, idOrders);
}
