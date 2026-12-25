# Databases

## SQLite wrapper and migrations

`SqliteDb`, `SqliteStmt`, `DbQuery` (`src/ui/3rdparty/sqlite/`) over the amalgamation in `src/3rdparty/sqlite/`. A DB per area; the schema versions are applied from the `.sql` migrations embedded as Qt resources: `ui/conf/migrations/`, `ui/stat/migrations/<db>/` (`traf`, `conn`, `conn_pending`, `conn_traf`), `ui/activity/migrations/`, `ui/appinfo/migrations/` (the app-info cache), `ui/dns/migrations/` (the Hosts Zones' names), `ui/virustotal/migrations/` (the cache of VirusTotal's reports).

All the DBs are re-created on a new version (`MigrateOptions::recreate`): the old file is renamed to `<db>.temp`, the new one gets the schema by `1.sql`, then the old data is imported. `user_version` is written last, after the import, and then, with the WAL written to the disk (`flushWal()`), the `.temp` is removed. So a DB without a version beside a `.temp` is an unfinished migration (an error, a killed process): the next start puts the `.temp` back in place of the new DB and migrates it again. After a failed import the managers go on with the new DB till the restart, and the retry drops what was written to it; so the import is retried once, a second failure leaves the new DB in use with the version set, and the `.temp` stays till the next version's migration overwrites it.

The old data is imported by the columns' names (`SqliteDb::copyTable()`), the apps backup's too (`ConfAppBackup`): a renamed column loses its values silently, unless both copy them from the old name (cf. `lan_only` → `block_inet`).

A DB whose data doesn't survive the restart (Activity, the pending connections, the connections with Clear on Exit) is set by `SqliteUtilBase::setDbTemporary()`: `PRAGMA synchronous = OFF` and `FILE_ATTRIBUTE_TEMPORARY` on its files, so Windows keeps their pages in its cache. Call it after the `-wal` and `-shm` files are created (the first read or write); without the service the `-wal` is deleted on the last connection's close and recreated without the attribute, so it's set on every start. `StatConnManager` switches it by Clear on Exit at once (`setupByConfIni()`, `isDbTemporary()`).

With the service installed, the `-wal` (emptied) and `-shm` files stay after the last connection's close (`SqliteDb::setWalPersistent()`): a client opens the DBs read-only and may not create the files ("The service's profile" below), so without them it couldn't open the DBs while the service is stopped, and it doesn't open them again later. So a DB closed cleanly is told by the size of its `-wal`, not by its absence (`removeDbFilesToCleanOpen()`).

SQLite is built with `SQLITE_OMIT_TEMPDB`: query the schema with its name (`main.sqlite_master`), a bare `sqlite_master` crashes, and so does `ALTER TABLE ... RENAME COLUMN`.

No foreign keys (`REFERENCES`, `ON DELETE CASCADE`): a table's rows referring to another's are deleted by hand, in the same transaction as the referred row.

## The service's profile

`FortManager::setupProfile()` protects the profile's folder on the service's start, before the DBs are opened (`FileSecurityUtil::protectDir()`): the SYSTEM and the Administrators own and write the files, the Users read them. The folder's protected DACL (no inheritance) is set last and marks it as done: the next starts leave the folder as is, with the rights an administrator gave after it. The rights are set file by file, by the handles, not by Windows' propagation, which may follow the links. The existing files stay, only their rights and owners are changed.

The links in the folder are removed on its protection, their targets stay:

- A junction or a symbolic link, whoever owns it. The link's sign is read again after the rights' change.
- A hard link to a file not owned by the SYSTEM or the Administrators, or giving anyone else more than the read access: only this name of the file. The one to their other file is left as is, with its rights: they belong to the file, i.e. to its other names too.
- The profile's folder itself, by `FortSettings::initialize()` (`removeDirLink()`) on each start of the service, before the ini is read and the log is opened (`setupProfile()` logs it later, by `isProfileLinkRemoved()`): an administrator moves the profile by `profileDir`, not by a junction.

The service's folders are created again instead of the removed ones (`FortSettings::createPaths()`).

It's for the default folder (`FortSettings::isServiceProfilePath()`): the rights of a portable one, of a `profileDir`, and of a `cacheDir`, `statDir`, `logsDir` or `updateDir` outside it are up to the administrator. A new file which a client must write goes into its `userPath()`, not into the profile.

## Traffic statistics

The driver reports the traffic every 500 ms, and a write of a few counters rewrites the DB's whole pages (hundreds of MB per hour), so `StatManager` sums it in memory (`m_pendingTraf`, by the app ids) and writes it every 10 s (`flushTraffic()`), also before the hour's change, on the stop and before a backup. The reads don't write it: a code reading the traffic calls `flushTraffic()` first, a model once per its reset or refresh (`invalidateRowCache()`, cf. `AppStatModel`), not per row: the flush may change the rows' order. `getTrafficDay()` and `getTrafficMonth()` add the pending bytes to the DB's ones without a write: the graph's popup reads them every 500 ms. A client reads the file, so its traffic is up to 10 s old, but by the user's request (the Traffic window's Refresh, `-c traffic get`) `flushMasterTraffic()` has the service write it first; a crash loses as much. A failed write keeps the bytes for the next one, which counts them in its own hour.

The statistics' apps are by their paths (the `app` table), with the Program's id of the path in `conf_app_id`: updated by each PROC_NEW (`updateConfAppId()`, `appUpdated`; cleared by the one without a Program: the driver writes it after the Program's search), so it is of the last start only, and a path not started since its Program was added stays without it. An inherited Program isn't of the child's path, except a child process of the same file (`isOwnConfApp()`): a child of another file of the same wildcard, started with "Apply same rules to child processes", isn't counted to its group. The versions up to 3.22.5 wrote it to the child's path: such an old id isn't fixed on purpose, it stays till the path's own (not inherited) start.

The Traffic window's "Group by Programs" (`IniUser::statTrafGroupByApps()`, on by default) shows the paths of a wildcard Program as one row, by its name and icon, not struck out; the other Programs' rows stay by their paths, a path added as a Program of its own (e.g. by "Collect New Programs") too: it wins over the wildcard, as in the driver (the button's tooltip tells it). `AppStatModel` has the wildcard Programs' names and icons in memory (`m_wildcardApps`: the conf is another DB; the model is reset only when they change); without them its SQL is the plain one. Else it's a `UNION ALL` of the paths out of the groups, not aggregated, and of the groups by `conf_app_id` (`app_conf_app_id_idx`), whose names (a `VALUES` list with bound names: SQLite is built without JSON) and paths are taken after the aggregation: SQLite is built with `SQLITE_OMIT_AUTOMATIC_INDEX`, a join with the list scans it for each path. A group's row has the first app's id (stable for the selection) and the last one's path. A filter finds the whole group by any of its paths, or by the Program's name: `TextMatcher` checks the names in memory, the found ids go into the SQL. SQLite runs the filter's subquery for each part of the `UNION`, and `REGEXP` is slow: keep it one. `StatApp` is an app alone or, with `confAppId`, all the apps of its program: `StatManager`'s reads and `deleteStatApp()` take it.

## Transactions

Begin and end a transaction by `SqliteDb`'s functions (or `SqliteUtilBase`'s), never by the SQL text (`"BEGIN;"`, `"COMMIT;"`): a reading one by `beginTransaction()`, a writing one always by `beginWriteTransaction()` (`BEGIN IMMEDIATE`: a deferred one, upgraded to a write while another connection writes, fails at once with `SQLITE_BUSY`); end it by `commitTransaction()` or `endTransaction(ok)`. A failed `COMMIT` may leave the transaction opened, and the next ones couldn't begin: `SqliteDb::endTransaction()` and `SqliteUtilBase`'s functions roll it back, after `SqliteDb::commitTransaction()` the caller does it (cf. `HostZonesDb::endWrite()`: it reads the error first).
