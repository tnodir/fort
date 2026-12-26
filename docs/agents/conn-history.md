# Connections History

The allowed connections with their traffic, kept after they are closed: collected by `ConnTrafManager` (`stat/`), shown by `ConnHistoryWindow` (`form/conn/`). Off by default (`IniOptions::histEnabled()`): the Users can read the service's profile (`databases.md`), so the hosts of all the computer's users; the Setup Wizard's Statistics page offers it and tells about it. The blocked connections stay in the `conn` DB; the current speeds are the Activity's (`activity.md`). The driver has nothing of its own for it: `LogManager` gives the same CONN, FLOW_TRAF, FLOW_CLOSED and STAT_TRAF to both managers (`driver.md`).

## Data

The DB `<stat>-history` (`FortSettings::historyFilePath()`), the schema `stat/migrations/conn_traf/1.sql`, the SQL in `ConnTrafSql`:

- `conn` — a row per connection with its total bytes; `end_time` is of the last traffic while it's opened. `conn_id` isn't in the order of `conn_time`: a row is inserted by a flush.
- `conn_flow` — the opened connections' `flow_id`s: a row here means "opened".
- `traffic_host_hour` — all the connections' bytes by hour, program, host, port, protocol and direction; it outlives the `conn` rows. A long connection's bytes are in their own hours, but the hours of a single connection aren't known. The port is the remote one of an outbound connection, the local one of an inbound one (its remote one is random).
- `host` — the recorded name, else the address. `app.traf_time`, `host.traf_time`: the last hour of use, so the unused rows are deleted without a scan of `traffic_host_hour`.

`host_id` 0 with the port 0 is "Other": at most 500 hosts of a program an hour have rows (`ConnTrafIds::MaxAppHostCount`), the rest are summed there; a torrent has thousands of them. `ConnTrafIds` caches the current hour's ids and reads the hour's hosts back after a restart; a rolled back transaction clears it.

Not written: the loopback; the Local Network, unless `histLocalNet()` (and only while "Filter Local Network" is on: the driver has no flows of it otherwise); a proxied program's own flow, as the relay's one, logged under the same program, has the bytes.

## Writing

- The flows' bytes are summed in memory (`ConnTrafFlow`) and written once a minute by `flush()`: the closed flows, and the ones which have outlived a flush, so a new connection appears in 1-2 minutes and a short one is written once. All of them are written before the hour's change (the unwritten bytes are of `m_trafHour`), on the stop and before a clearing. A crash loses what isn't flushed.
- The closed flows wait for the flush too: a host name resolved after the CONN comes by `updateConnHost()`, taken only for the process and address waited for (`m_hostWaits`, 5 s).
- A `flow_id` is reused by another connection after the flow's closing, maybe before its write, or its FLOW_CLOSED is lost: a CONN of another process, protocol, addresses or ports (`isSameConn()`) closes the flow (`closeReusedFlow()`), moves it with its bytes to `m_replacedFlows` and gets its own row; a previous run's one (`m_openConns`) is closed with its last traffic's `end_time`. A CONN not for the history (the loopback) does it too, else its bytes are added to the previous connection. The same connection's repeated CONN continues its row: the driver keeps a flow's process and addresses over its reauthorizations.
- `finishFlowWrites()` changes the flows after the commit only: a failed write keeps them for the next one, at most 10000 closed ones.
- FLOW_CLOSED has the bytes since the driver's last tick: they are added (the Activity ignores them). It may come after the process's exit, so a flow isn't closed by PROC_EXIT; the lost ones are closed by STAT_TRAF's inactive process.

## Restart, reboot and lost connections

The flow ids survive the service's restart, not a reboot. `restoreOpenConns()` deletes the `conn_flow` rows older than the boot and keeps the others in `m_openConns`; the driver logs such a flow's CONN again by its next traffic only, then `continueOpenConn()` goes on with its row and its old `conn_time`.

The driver logs a flow's CONN once (`FORT_FLOW_CONN_LOGGED`, `driver.md`), whether the history is enabled or not. So the connections opened before its enabling aren't collected: neither their later traffic, till the service's restart (then they are logged again as new ones). The tooltip of the Options' "Collect history of connections" says it.

A connection closed while the service was stopped has no FLOW_CLOSED. `closeLostConns()` finds them by each flush among the ones not logged again: a TCP one is lost, if it isn't in the system's table (`TcpTable::readConns()`; after a read error it's checked by the next flush); another protocol's one by the second flush, as the system closes an idle flow itself in 71-80 s (the UDP table has sockets only, without remotes). They keep the last traffic's `end_time` (`m_closedConns` with 0).

## Limits and clearing

- `histConnKeepDays()` (30) and `histConnKeepCount()` (1M) limit the connections, `histTrafKeepDays()` (a year) the hourly traffic; -1 days or 0 count is no limit. `deleteOldRows()` runs once an hour and on the options' change, by at most 50000 connections and 24 hours a flush, the rest by the next ones. The opened connections aren't deleted. The file isn't shrunk.
- `histConnKeepCount()` keeps the newest rows by `conn_id`, counted (its ids have gaps after `clearAppHistory()`): ~40 ms on 1M rows.
- The disabled history creates no file, but an existing one is opened and cleared by the limits. After a failed opening (no history till then) it's tried again by `flush()`'s timer once a minute while the history is enabled, and by the next `iniChanged()`; the connections opened meanwhile aren't collected, as the ones opened before the enabling.
- `clearHistory()`, `clearAppHistory()` (also `-c history clear <app-path>|all`) delete the hourly traffic too and VACUUM, on the main thread. The rows' ids are reused after it. An opened connection gets a new row by its further traffic only, with its old start (`ConnTrafFlow::cleared`, `OpenConn::connId` 0).
- `historyChanged()` is the one signal for the writes, the deletion and the clearing, coalesced for 500 ms.

`ConnTrafManagerRpc` reads the file, read-only. It doesn't exist till the history is enabled, so the client opens it on the start or by the first `historyChanged()` after its creation: a reader checks `HistoryModel::isDbOpened()`.

## Models

`HistoryModel` (`model/`) is the base of `ConnHistoryModel` (the Connections tab) and `TrafHistoryModel` (the traffic's tabs: Programs, Hosts, Ports): it reads at once the first 5000 rows by the sort (`maxRowCount`) and the totals of all the found ones, without the batches of `ConnSearchModel`. The totals are summed by the loaded rows, a second query (`sqlTotals()`) reads them only at the limit; the traffic's groups aren't counted then (-1).

- Only the active model (`setActive()`: the shown window's current tab) reads; a change of a hidden one's filter or data is read by its activation.
- `historyChanged()` reloads it; not `TrafHistoryModel` for a period over 30 days (`isAutoReloaded()`: seconds on a torrent's history), which is reloaded by Refresh or a filter's change.
- `rowIdAt()` keeps the selection over a reload: not by the DB's id alone, it's reused after a clearing (`ConnHistoryModel` adds the connection's time).
- The programs' names aren't in the DB: the search finds the `app_id`s in memory (`sqlTermAppIds()`), the sort by a program uses the SQL function `HISTORY_APP_ORDER` with the ids sorted by the text.
- `ConnHistoryFilter` is shared by the tabs, but `onlyOpened` is of the connections only. The connections are the ones overlapping the period (an opened one overlaps it without traffic too), with the bytes of the whole connection; the traffic is from the start of the period's first hour. The program is the row's own one, not the inherited one (unlike the Connections window). A part of an address is found on the traffic's tabs, a whole one only on the Connections tab.
- `TrafHistoryModel` groups by `TrafHistoryGroup`: only the group's fields of a row are filled, `hasColumn()` tells the others' columns, hidden by the window. The current tab sets the group (`tabTrafGroup()`).

## Window

`ConnHistoryWindow` (`WindowConnHistory`, `window show conn-history`; of `ConnBaseWindow`, `ui-layer.md`), dockable: a common header with the filters (`ConnHistoryFilterArea`), the tabs over a `QStackedWidget` (the Connections table's page and the traffic's one, shared by its three tabs: the same model, view, sort, columns' widths and graph), a hint instead of the tables while there's no DB. The client doesn't know whether the service has opened the DB, so with the history enabled the hint tells of the possible failure; a file opened by the client but not by the service isn't shown as a failure. The filter area's period (`comboPeriod()`) is beside the tabs, followed by the rows' count: the header is too long for them in a narrow window. The found rows' bytes are in the line under the tables. `histEnabled()` is switched by the Options' Statistics page only; while it's off, the totals' line over an existing DB says that the history isn't collected. The filters, the period and the tab aren't saved; the geometry, the columns, the units and the graph are.

The traffic tabs' graph: `traffic-graph.md`, "The Connections History's graph".
