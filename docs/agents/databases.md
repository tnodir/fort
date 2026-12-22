# Databases

## SQLite wrapper and migrations

`SqliteDb`, `SqliteStmt`, `DbQuery` (`src/ui/3rdparty/sqlite/`) over the amalgamation in `src/3rdparty/sqlite/`. A DB per area; the schema versions are applied from the `.sql` migrations embedded as Qt resources: `ui/conf/migrations/`, `ui/stat/migrations/<db>/` (`traf`, `conn`, `conn_pending`, `conn_traf`), `ui/activity/migrations/`, `ui/appinfo/migrations/` (the app-info cache), `ui/dns/migrations/` (the Hosts Zones' names).

A DB whose data doesn't survive the restart (Activity, the pending connections, the connections with Clear on Exit) is set by `SqliteUtilBase::setDbTemporary()`: `PRAGMA synchronous = OFF` and `FILE_ATTRIBUTE_TEMPORARY` on its files, so Windows keeps their pages in its cache. Call it after the `-wal` and `-shm` files are created (the first read or write); the `-wal` is deleted on the last connection's close and recreated without the attribute, so it's set on every start. `StatConnManager` switches it by Clear on Exit at once (`setupByConfIni()`, `isDbTemporary()`).

SQLite is built with `SQLITE_OMIT_TEMPDB`: query the schema with its name (`main.sqlite_master`), a bare `sqlite_master` crashes.

No foreign keys (`REFERENCES`, `ON DELETE CASCADE`): a table's rows referring to another's are deleted by hand, in the same transaction as the referred row.

## Transactions

Begin and end a transaction by `SqliteDb`'s functions (or `SqliteUtilBase`'s), never by the SQL text (`"BEGIN;"`, `"COMMIT;"`): a reading one by `beginTransaction()`, a writing one always by `beginWriteTransaction()` (`BEGIN IMMEDIATE`: a deferred one, upgraded to a write while another connection writes, fails at once with `SQLITE_BUSY`); end it by `commitTransaction()` or `endTransaction(ok)`. A failed `COMMIT` may leave the transaction opened, and the next ones couldn't begin: `SqliteDb::endTransaction()` and `SqliteUtilBase`'s functions roll it back, after `SqliteDb::commitTransaction()` the caller does it (cf. `HostZonesDb::endWrite()`: it reads the error first).
