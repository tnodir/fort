#include "sqlitedbext.h"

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

void extLower(sqlite3_context *ctx, int argc, sqlite3_value **argv)
{
    Q_ASSERT(argc == 1);

    const auto textLower = valueTextUtf8(argv[0]).toLower();
    const auto result = textLower.toUtf8();

    sqlite3_result_text(ctx, result.data(), result.size(), SQLITE_TRANSIENT);
}

bool createExtLower(struct sqlite3 *db)
{
    return sqlite3_create_function(db, "LOWER",
                   /*nArg=*/1,
                   /*eTextRep=*/(SQLITE_DETERMINISTIC | SQLITE_UTF8),
                   /*pApp=*/nullptr,
                   /*xFunc=*/&extLower,
                   /*xStep=*/nullptr,
                   /*xFinal=*/nullptr)
            == SQLITE_OK;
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

bool createExtRegexp(struct sqlite3 *db)
{
    return sqlite3_create_function(db, "REGEXP",
                   /*nArg=*/2,
                   /*eTextRep=*/(SQLITE_DETERMINISTIC | SQLITE_UTF8),
                   /*pApp=*/nullptr,
                   /*xFunc=*/&extRegexp,
                   /*xStep=*/nullptr,
                   /*xFinal=*/nullptr)
            == SQLITE_OK;
}

}

void SqliteDbExt::registerExtensions(SqliteDb *sqliteDb)
{
    struct sqlite3 *db = sqliteDb->db();

    createExtLower(db);
    createExtRegexp(db);
}
