# DNS forwarder and host names

The service's DNS forwarder, its Hosts Zones' DB and the Connections' host names. The driver's Hosts Zones (`ADDHOSTIPS`) and the `host()` filter: `conf-model.md`.

## The forwarder

`DnsManager` (`ui/dns/`, over `src/dns/`'s `FortFirewallDnsLib`) runs only in the service (else the DNS tab shows `OptBasePage::createNoServiceWarning()`), by `FirewallConf::dnsForwarderEnabled()` ("Filter DNS", off by default). It listens on `127.0.0.1:53` and `[::1]:53`, UDP and TCP (`DnsListener`).

- The NRPT rule (the Dnscache's `Parameters\DnsPolicyConfig`: namespace `.` to `127.0.0.1`; `dns/redirectByNrpt`, on by default, Windows 7 too) is added while it runs and removed on its stop and on the service's start (after a crash); its change while started replaces the rule and restarts the check. The c-ares sockets bypass the Dnscache.
- With any NRPT rule Chromium sets `unhandled_options` (`dns_config_service_win.cc`, `kIncompatibleResolutionPolicy`): Chrome and Edge use `getaddrinfo`, so no HTTPS records (type 65, passed as is) and no ECH. ECH needs an upstream returning HTTPS records with `ech`: DoH providers do; plain DNS may not (on the test VM's network every such UDP answer is lost, and the forwarder answers SERVFAIL by c-ares's timeout, up to 2 s per server).
- Without the rule the user sets the adapters' DNS servers to `127.0.0.1`/`::1` (the tooltip says so): then no name resolves while the forwarder doesn't work.
- `dns_forwarder_enabled` reaches the driver only with the Service (`ConfData::writeConfFlags()` by `ConfDriverState::isService`: else the device's client is the UI process; `ConfManager::driverConfState()` holds the driver's values not in `FirewallConf`). The driver then allows the Service's connections (`conn->is_fort_service`: the process which opened the device; `FORT_CONN_REASON_DNS_FORWARDER`) after the flags and the address groups: traffic is collected, an unknown exe is logged as a new allowed App without an alert (`FORT_LOG_FLAG_OPT_ALERTED`).
- They and the outbound loopback ones to the forwarder's port 53 (`fort_conf_conn_loopback_allowed()`: before the conf, also with "Filter Local Addresses", else the Dnscache's queries would be asked or blocked) are permitted hard (`permit_hard`: the write right cleared, so another sublayer's soft block, e.g. a VPN's DNS leak protection, can't override them; against a hard block the sublayers' order decides).
- The Filter Simulator's connection is the Service's by its "DNS Forwarder" flag (`dnsForwarder=1`); a Connections window's one only by the reason `FORT_CONN_REASON_DNS_FORWARDER`.

### Status

`DnsForwarderStatus` goes to the clients on init and on change (`Rpc_DnsManager_updateState`): the DNS tab warns under "Filter DNS"; `dns report` exits with 70 + the status (a new status goes before `StatusCount`). A failed start is retried only on the conf's or the ini's change. The errors:

- not started: mixed, invalid or unsupported servers (`DnsResolver::isSupported()`), or the listener's error, e.g. port 53 busy;
- the NRPT rule not added, or the system's queries not received (below);
- while receiving: the Hosts Zones' DB not opened or not written by the last sync (SQLite's text; a failed Zone keeps its old names till a later sync); `StatusBlockZonesError`: an enabled Block Zone with its cache file but no names in the DB (DB not opened, not retried till the restart, or the fill failed, e.g. the file being rewritten by its download): its queries and waiting answers get `SERVFAIL`; `StatusBlockZonesNotUpdated`: an enabled Block Zone without its cache file: its names are resolved; `StatusProxyDnsNoServers`: a Proxy takes the DNS queries, but `dns/servers` aren't plain ones (below).

### NRPT check

After the start `DnsSystemQueriesCheck` resolves a unique `.invalid` name by `QHostInfo` (the Dnscache), answered `NXDOMAIN` by the listener; the status is checking till the end, then started or `StatusQueriesNotReceived` (with or without the rule).

- A failed check is repeated on a query received, at most once a minute (`recheckQueriesNotReceived()`): the rule may apply, the adapters' servers be set or a blocking filter removed later (a user's Windows 10 1809 with Kaspersky; 22H2 applies the rule at once).
- A servers' test (the DNS tab's Test, its "System's DNS queries" line; `dns test`) checks again in any started state (the Filter Simulator's host name is `noForwarder` meanwhile).
- Causes: without the rule, the adapters' servers not set to the loopback (`DnsPage::queriesNotReceivedCause()`); Windows 7's Dnscache doesn't apply the rule (before Windows 8 the warning says to set the adapters' servers or `dns/servers`, else `StatusNoAdaptersServers`, whose warning doesn't offer the rule, `noAdaptersServersText()`; the check then passes); Group Policy NRPT rules; another WFP filter blocking the loopback's port 53 (AmneziaVPN's "Block all DNS" with "Allow DNS-Server", in its own sublayer, cut the listener and the upstream alike: hence the hard permit). Without the forwarder the blocked ports cut the Dnscache too (`DnsPage::forwarderWarningText()`).

### Blocking

`FirewallConf::blockDnsPorts()` ("Block ports 53 and 853 for other programs", off by default; the tooltip says to enable it after checking names resolve) makes the driver block, while `dns_forwarder_enabled` (it doesn't know whether the forwarder runs), the outbound UDP/TCP to remote port 53 (`FORT_CONN_REASON_BLOCK_DNS`) and 853 (DoT/DoQ, `FORT_CONN_REASON_BLOCK_DOT`) of programs other than the Service, to non-loopback addresses (`fort_conf_conn_dns_blocked()`: after Block All, before LAN and Internet). DoH (port 443) bypasses it, as the tooltips say.

A query's name listed by an enabled Zone of `dns/blockZones` gets `NXDOMAIN` with a SOA (negative caching) without asking upstream, even if a `host()` filter lists it (`DnsManager::checkQuery()`). So does an answer whose CNAME target or HTTPS/SVCB TargetName (root `.` skipped; `DnsAnswer::targetNames()`: a tracker behind the site's subdomain) is listed, or whose name got listed since the query, without adding its IPs (`matchAnswer()`).

- "Block Zones" is a `HostZonesSelector` (a `ZonesSelector` of the Hosts Zones by `MaskSelector::listedMask()`).
- The master clears the bit of a removed Zone (its id can be reused) and of one whose new source isn't a Hosts type (`ConfZoneManager::updateDnsBlockZones()`, saved by `ConfManager::saveIniChanged()`, notifying the clients).

### Upstream and ADDHOSTIPS

Other queries go to `dns/servers` (a string list) by their protocol's resolver (`DnsResolver::create()`): `DnsPlainResolver` (a c-ares channel on its own thread) asks them, else the adapters' DNS servers (re-read by c-ares on network changes; their loopback ones removed, below); `DnsHttpsResolver`/`DnsHttp3Resolver` (below).

The answer's A/AAAA and HTTPS/SVCB `ipv4hint`/`ipv6hint` (RFC 9460; of the query's name, as a CNAME's addresses, and of the record's target) are added by `ADDHOSTIPS` before the answer is sent (`SERVFAIL` if the driver fails):

- to the Hosts Zones the driver's conf references (`HostRefs::zonesMask()`: the driver doesn't know the Zones' types; another Zone's IPs would only fill its table) and the `host()` filters listing the query's name or a target (addresses of the last canonical name, hints of the records' targets);
- matched at the answer, as they may change since the query: the Zones' names in the DB (synced on `zoneUpdated`/`TaskManager::zonesUpdated`; unmatched at once on `zoneRemoved`), the filters' names by a `HostMatcher` rebuilt on `hostRefsChanged`;
- for the max TTL plus 60 s (`ttlMargin`: programs connect after the answer, a TTL may be 0); a CNAME's shorter TTL doesn't limit it (rare; caching programs would lose the addresses sooner).

The Dnscache's cached answers bypass the forwarder, so it is flushed (`DnsUtil::flushResolverCache()`) on the start, on the Block Zones' and Zones' names' changes and when a filter's new name or an enabled Hosts Zone gets referenced (`DnsManager::updateHostRefs()`; a removed reference's names just stop adding IPs).

The answer is built on the c-ares thread (`DnsAnswer`: the client's id, the upstream's EDNS cookie removed, truncated with `TC` over the client's UDP size) and queued to the service's thread. A loopback query with the id and question of one the resolver waits for (`ares_send_dnsrec()`'s qid; c-ares's cache is off, a cached answer has no qid) is a loop (the adapters' DNS or `dns/servers` include the listener): `SERVFAIL` (`checkLoopQuery()`, both resolvers).

The adapters' loopback servers (`127.0.0.0/8`, `::1`; set to the forwarder without the rule, or c-ares's default `127.0.0.1` when the system has none) would loop: `DnsPlainResolver` opened without servers removes them on open and before a query when the channel's servers changed (`ares_channel_remove_loopback_servers()` of `dns/aresprivate.c`, by `servers_generation`), updating them by `ares_servers_update()` as the system's ones: `ares_set_servers_csv()` would set `ARES_OPT_SERVERS` and stop the re-read on network changes. `dns/servers` isn't filtered (a local resolver on `127.0.0.2` is valid). With none left a query fails by `ARES_ENOSERVER`: without `dns/servers` the status is `StatusNoAdaptersServers` (updated on the next query after a network change, `hasServersChanged()`); the Test's adapters' row shows the c-ares error.

### Local names

While `dns/servers` is set, local names go to the adapters' DNS servers (`DnsManager::queryResolver()`, after `checkQuery()`): routers know them (`nas.lan`), upstream answers `NXDOMAIN` (cf. Portmaster's `GetResolversInScope()`). `m_adaptersResolver` is always opened (without `dns/servers` it resolves all names, `m_upstreamResolver` is null; its failure fails the start by `StatusInvalidServers`: local names mustn't leak upstream), asking all the adapters' servers, not only LAN ones. No option turns it off.

`DnsLocalNames::isLocal()`: a single label; under `local`, `home.arpa`, `lan`, `home`, `internal`, `intranet`, `private`, `corp`; the reverse domains of private, link-local and ULA addresses; the adapters' search domains (read from the channel by `dns/aresprivate.c` over `ares_private.h`: no public API; taken per query, the set rebuilt on change).

### Multicast fallback

With the NRPT rule the Dnscache takes only the forwarder's answer and doesn't fall back to LLMNR, NetBIOS and mDNS (Windows 7, applying no rule to local names, and the Dnscache without the rule fall back themselves; the name is then resolved twice, harmlessly). So `DnsManager::processAnswer()` resolves an A/AAAA query of a local name answered `NXDOMAIN`/`SERVFAIL`/error again by `DnsMulticastResolver` (`resolveMulticast()`), then `sendAnswer()` (Block Zones, `ADDHOSTIPS`, the host name).

- The name (`DnsLocalNames::multicastName()`): a single label; the label of a name under a search domain (the Dnscache sends `PC` as `PC.<suffix>`); a `.local` name as is; not other local domains (`nas.lan`: routers only, as in Portmaster).
- Async `DnsQueryEx()` with `DNS_QUERY_MULTICAST_ONLY` (LLMNR and mDNS; no flag adds NetBIOS; these don't reach the forwarder); the answer is built for the original question (`DnsAnswer::setAddresses()`, max TTL). `DNS_INFO_NO_RECORDS` gives `NOERROR` without records; another error (~1 s timeout for an unknown name; an immediate error doesn't set the result's status) sends the original answer. Each Dnscache repeat (~1 s) is resolved anew.
- No `DnsQueryEx()` in Windows 7: the `win7` build doesn't call it (`resolve()` gives false).
- A pending query isn't canceled on the forwarder's restart: its callback (a system thread) posts only while the resolver lives (`DnsMulticastOwner` under its mutex).

On an adapter without a DNS suffix (and no global search list) the Dnscache doesn't send a bare `PC` to the rule's server: it fails at once, unseen (a global `SuffixSearchList` replaces the adapters' suffixes). A hosts entry still resolves, and so does the bare name with DWORD `HKLM\SYSTEM\CurrentControlSet\Services\Dnscache\Parameters\AllowUnqualifiedQuery`=1 (applied at once; it goes to the rule's server by `getaddrinfo` too, and after `NXDOMAIN` (not `SERVFAIL`) the system falls back to LLMNR and mDNS; without a rule bare labels go to the adapters' servers first). So while the rule is added, `DnsManager` sets it by `dns/allowUnqualifiedQuery` (on by default; in the `win7` build too, for 32-bit Windows 8/10) by `RegValueBackup` (`util/regvaluebackup.h`): the replaced value (empty string for absent) goes to `_Fort_AllowUnqualifiedQuery` beside it, none if already 1; a value already 1 keeps its backup, so a crashed service's remnant isn't taken for the user's. `closeForwarder()` (also on the service's start) and the uninstall restore the old value only if still 1 (the user's change stays), then remove the backup.

## DNS over HTTPS

The `https://` URLs of `dns/servers` (RFC 8484; `DnsHttpsServer`, `DnsHttpsResolver`). A list mixed with plain addresses isn't used (`isMixedServers()`: no start, a warning under the servers' field).

- The server's address is the URL's host or the host name's `ip` parameter (`https://dns.example/dns-query?ip=192.0.2.1`, as in Portmaster); a name without it is refused: the system would ask the forwarder itself.
- The query (`application/dns-message`, id 0) is posted by `QNetworkAccessManager` to the URL by the address, with the host name as `setPeerVerifyName()`: Schannel's SNI and certificate check, while `Host`/`:authority` is the address. HTTP/2 needs ALPN (Windows 8.1+): Quad9 and Applied Privacy answer 505 to HTTP/1.1.
- Servers are asked in order (`DnsServersResolver`, the base of `DnsHttpsBaseResolver` and `DnsProxyResolver`): the next on an error (network, HTTP, 4 s timeout, not a DNS response), `SERVFAIL` after the last, without the adapters' servers; a failed server goes last for 5 minutes. No redirects (their host would be resolved by the forwarder), no cookies.
- `DnsTest.httpsResolver` asks local HTTP servers (`setServers()`).

### HTTP/3

`DnsHttp3Resolver` (the `h3://` URLs, otherwise as `https://`; not in the `win7` build) uses async WinHTTP: a query's `Http3Request` is called back in WinHTTP's threads, deleted on its handle's closing, and posts its result by `DnsHttp3Owner`, which outlives the resolver.

- HTTP/3 only (`WINHTTP_OPTION_HTTP_PROTOCOL_REQUIRED`: no TCP fallback after QUIC's 3 s timeout; another protocol is an error), to the host name with the address as `WINHTTP_OPTION_RESOLUTION_HOSTNAME`, no redirects or cookies; up to 64 KB read.
- Windows 10's WinHTTP rejects `WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL` (error 87): `isSupported()` tries it on a temporary session: `StatusUnsupportedServers` (the `win7` build takes `h3://` for invalid plain servers). Without a WinHTTP session `open()` fails: servers invalid.
- `DnsTest.DISABLED_http3Resolver` asks public servers.
- The QUIC is sent by the System (pid 4, the kernel's msquic; checked on Windows 11), not the Service: the driver allows the System's outbound UDP to remote port 443 of `dns_http3_addrs_off` (`fort_conf_conn_dns_http3_allowed()` in `fort_conf_conn_fort_service_allowed()`: `FORT_CONN_REASON_DNS_FORWARDER`, hard; any such System connection). The list (`ConfDriverState::dnsHttp3Ips` by `DnsManager::http3ServerIps()`; `FortManager` rewrites the conf on `http3ServerIpsChanged`) has the started forwarder's and the running tests' `h3://` servers; not gated by `dns_forwarder_enabled`, so a test's servers are allowed with the forwarder disabled too. The Filter Simulator's System program has pid 4; its "DNS Forwarder" flag doesn't make it the Service.

## Providers and the servers' test

The DNS tab's combo box puts a provider's servers (`ui/dns/data/providers.json`: Portmaster's providers and Control D, by their DoH URLs) into the servers' field (`DnsUtil::splitServers()`: commas, spaces, new lines), which is the option's value; the index follows the field (0: the adapters' servers of empty text; -1 with the "Custom" placeholder). After changing the list run `DnsTest.exe --gtest_also_run_disabled_tests --gtest_filter=*providersServers` (network, manual only).

The Test button (service only) asks each server for `example.com` by `DnsServersTest` on the service (a resolver per server, in parallel, 5 s at most; none asked with an invalid server; with mixed protocols each result is `StatusMixed`): started by `Rpc_DnsManager_testServers`, each result back to that client by `Rpc_DnsManager_serverTested`. `dns test` tests the ini's servers, replying at the end (`ProcessCommandResult::isResultDeferred`, `ControlCommandManager::sendResult()`; the client waits longer, `resultWaitMsecs()`); a server not answering NOERROR makes it an error.

## The Hosts Zones' DB

`HostZonesDb` (`hosts.db` in the cache folder; open while the forwarder runs) matches the Hosts Zones' names, filled from their cache files, recreated on its version's change. A test or tool using it needs `Q_INIT_RESOURCE(dns_migrations)`, else it has no tables.

- `host(name, name_mask, sub_mask)`: per name, the Zones listing it and those listing its subdomains; `host_pattern`: the other masks' names, also in memory (`HostPattern`); `host_zone`: each Zone's cache file's `bin_checksum` and the `subdomains` flag its names were loaded with.
- The service's thread (queries, RPC) doesn't write it: `DnsManager::syncZones()` passes the cache files to `HostZonesSync` (a worker with its own connection, one job at a time, a request meanwhile runs after it), which rewrites only the Zones whose checksum or flag differ (`TaskInfoZoneDownloader::syncHostZone()`, a transaction per Zone: matches read the old names till the commit) and removes those without a cache file or no longer of a Hosts type; a file of another checksum (being downloaded) keeps the old names. Then the service's connection reloads the patterns; the forwarder's stop waits for the Zone's transaction.
- A disabled Zone's names stay: `match()` returns the enabled Zones (`setEnabledMask()`) of the mask, no lookup when none is. Only Zones having their own names in the DB are enabled (`HostZonesFill`: of their cache file's checksum and flag since the DB's open, or the old names till an update's commit). Disabling and removal act at once (an id may be reused, also while stopped, so names of another checksum found on open aren't the Zone's own), enabling after the commit.
- While an enabled Zone with a cache file but no own names is filled (first fill, new Zone, recreated DB, updated or id reused while stopped), the listener is paused (`DnsListener::setPaused()`: queries wait in the system's buffer for datagrams, as an unread one disables Qt's socket notifications, and in Qt's for TCP), so none of its names is answered unblocked; the NRPT check waits for the resume.
- A name's lookups (it and its parents) run in one read transaction: per-statement transactions are several times slower. After a write `PRAGMA shrink_memory` (~18 MB kept after 490K names).

## The Connections' host names

`conn.remote_host` (`LogConnJob`; `conn list`'s `host`) is the name the program asked. The Remote Host Name column shows it, else the PTR name of `HostInfoCache`, looked up again when shown 10 minutes after the last lookup (a failed lookup keeps the old name, no PTR record loses it).

- The master's `DnsClientManager` listens to the DNS Client's ETW event 3008 (`DnsEtwListener`; also for cached answers; none on Windows 7) and keeps the name by process id and each address (IPv4 comes mapped to IPv6) for an hour after the last answer: the event has no TTL, programs keep addresses in caches and pools (a reused process id gets the name of the same address only). The listener's session stopped by another process (e.g. `logman stop`: the trace ends, the flushes fail; `DnsEtwListener::isSessionLost()`, `sessionLostChanged()`) is reopened at once, but not sooner than 10 s after the last open (no loop of a session lost at once); a failed open is retried every 10 s. The flushes' round requested meanwhile is kept by the next open, the query events' filter is restored by it.
- `LogManager::processLogEntryConn()` takes it by process id and remote address (`ProcessIpKey`), else the forwarder's last answer's name for the address (`DnsManager::addConnHostName()`: any process, as the forwarder answers the Dnscache; process id 0, TTL plus 60 s), which comes before the connection, so the row is stored named; a CDN's address of several names may get another one till the process's event.
- The events come by the session's flush timer (100 ms on Windows 8+, `EVENT_TRACE_USE_MS_FLUSH_TIMER`; else 1 s), the driver's log every 500 ms: a first connection is usually logged before its event. So `StatConnManager` (and `PendingConnManager`) keeps a connection logged without its name waiting 5 s (`m_hostWaits`: the key and the newest conn id before it); `hostNameAdded` (a new or changed name; not the forwarder's) names its rows by `UpdateConnHostsJob` (`remote_host IS NOT` the name after that id: replaces the forwarder's name). `connHostsChanged(connIdMin)` (RPC too; only when a row changed) makes `ConnListModel` refresh and the search models (`ConnSearchModel`, `AppPendingConnSearchModel`) set their loaded rows' names after the id (`loadConnHosts()`).
- The search matches the stored name, not the PTR one; a new row unmatched before its name came isn't re-matched till the next search.
- "Add Filter" and "Copy as Filter" add the name as `Host()` beside the remote IP (`FilterLineText::addConnAddresses()`: in one line both must match).
- Connections opened before the service's start and logged again get the previous run's live flows' names: `ActivityManager::restoreFlowHosts()` reads the old Activity DB's `flow.remote_host`s before recreating it (not of a run before the boot, `OsUtil::bootTime()`: pids are reused), kept by `DnsClientManager::addFlowHost()`.
- `DnsClientManager`'s names are written on stop to `dns-hosts.bin` in the cache folder (`DnsHostsFile`: a header with the write time, then sections of a tag and a size, an unknown one skipped, so a later version adds a tag) and read back on start with their remaining times, all or none, not of a run before the boot; a crash loses them.

## The queries' processes

`DnsQueryProcessMatcher` (`src/dns/dns/`; for the DNS via a program's proxy) matches the forwarder's queries from the Dnscache to the processes asked them, by name and type, with the DNS Client's ETW events of `DnsEtwListener` (`setQueryEventsEnabled()` adds 3006 and 3010 to the provider's events' filter):

- 3010 (the Dnscache sends a query to a server: one per packet, the retries and TCP after `TC` too) is written 0.1–0.8 ms before the packet; its `ClientPID` is the process (Windows 11 28000; none on Windows 10 22H2). Without it the process is of an unused 3006 (written by the process itself, also for the merged queries and the cached answers) up to 20 ms before, the proxied one winning (`setIsProxied()`), then the earliest; a 3010 without `ClientPID` is taken only after a later round, as its 3006 may come after it. A name's process is remembered for 10 s for the retries and TCP (no 3006). A 3010 older than 2 s is dropped: a query received later (e.g. the listener paused) gets no process.
- The events come at once by a flushes' round (`requestFlush()`, `flushed()`: two `EVENT_TRACE_CONTROL_FLUSH` in a row on the listener's thread, one round for the requests made before it starts; one FLUSH delivers only the buffers flushed by the previous one). On the Win11 VM a round takes 0.1–0.17 ms and ~50–100 µs of CPU in the process and as much in the system; the trace's thread gets the events up to 0.6 ms after the round's end. So the rounds go on while a query waits, without a timer between them (on the VM every timer, also of high resolution or with `timeBeginPeriod(1)`, waits ~15 ms), and a query times out after 5 ms and 2 rounds: process 0, the query goes directly. A query is matched in 0.2–2.4 ms, in 0–5 rounds.
- The process's proxy for the query to a server: `ConfBuffer::writeProcProxy()` → `DriverManager::readProcProxy()` → `DriverCommon::procProxyId()` (the driver's App of the process, its child ones too; `proxy.md`'s "The process's proxy"), then the proxy's Zones by the name's Hosts Zones (`DriverCommon::proxyZonesNameSkipped()`). The matcher's `setIsProxied()` takes the pid and the name: the same decision as the route's.
- The events' timestamps are of QPC (`PROCESS_TRACE_MODE_RAW_TIMESTAMP`; else of the system time), as `DnsEtwListener::currentTimeUs()`.
- Tests: `DnsQueryProcessMatcherTest` on synthetic events. `DnsEtwListenerTest.DISABLED_queryEvents` (a lookup's events, the rounds' lags and costs) and `DISABLED_matchQueries` (lookups matched with and without `ClientPID`) need the administrator's rights; they run beside the service by their own session `FortFirewallDnsTest`.

## The queries through a proxy

`DnsProxyResolver` (a resolver per proxy, `setProxy()`) sends the queries to the plain `dns/servers` (an address with an optional port, `parseServers()`; without them it doesn't open: the adapters' DNS servers aren't asked through a proxy) by TCP through the proxy's tunnel (`ProxyTunnel`, `proxy.md`: SOCKS5 or HTTP `CONNECT` to the server's address and port); no SOCKS5 `UDP ASSOCIATE`.

- A connection per server (`DnsProxyConn`), reused: its queries pipelined by their own ids, the responses in any order (RFC 7766); closed after 10 s idle. A reused connection closed with queries pending (the server's idle timeout) resends them by a new one; a new connection's closing is the server's failure.
- The servers in turn, as DoH's (`DnsServersResolver`: 4 s per server, a failed one asked last for 5 minutes). The target's failure (the proxy's reply, the timeout awaiting the SOCKS5 `CONNECT`'s reply, the open tunnel's error, the answer's timeout, which closes the connection with its other queries) asks the next server; the proxy's failure (not connected, the greeting or authentication, the handshake's timeout, no addresses) asks no other server. With none left the answer is `REFUSED` (`failedRcode()`; the Dnscache doesn't cache it, the client gets 11001 at once), not `SERVFAIL`; the upstream's own `SERVFAIL`/`NXDOMAIN` passes as is.
- The proxy's addresses are `ProxyServer::addresses` (resolved by `ProxyManager`; none: `REFUSED` "No proxy addresses", as the relay's). `setProxy()` with another server (type, host, port, credentials) closes the connections, resending their queries by the new one.
- The tunnels are the Service's own connections (no redirect records): their traffic isn't the Program's, their errors aren't in the Proxies window's per-proxy state.
- A loop (a local proxy to the listener's address): `isOwnQuery()` by a connection's pending id and question.
- Tests: `DnsProxyResolverTest` with `FakeProxy` (`ProxyTest/fakeproxy.cpp`, linked by `DnsTest` too) answering the queries in the tunnel.

### The route by the program's proxy

`DnsProxyRouter` (`ui/dns/`, owned by `DnsManager`) sends a query of a process whose Program's proxy has "Proxy DNS" (`ConfProxyManager::proxyDnsMask()`) through the proxy's `DnsProxyResolver`, the others to `m_upstreamResolver`; the local names (`DnsLocalNames`) and all names without `dns/servers` go to the adapters' servers as before, never through a proxy.

- Enabled (`isEnabled()`) while the forwarder runs with plain `dns/servers` (`DnsProxyResolver::parseServers()`; DoH isn't sent through a proxy yet), the proxies are enabled (`FirewallConf::proxyEnabled`; no `ProxyManager` on `win7`), a proxy takes the DNS queries and `DnsClientManager`'s `DnsEtwListener` (`listener()`) is opened (not on Windows 7). Only then the listener's query events are enabled and a `DnsQueryProcessMatcher` exists: the other queries cost nothing. Updated by `ConfProxyManager::proxyDnsMaskChanged` and `DnsManager::setupByConf()`; its stop sends the waiting queries directly, the forwarder's stop drops them.
- A query waits for its process (0.2–5 ms, the matcher's): process 0 (no event in time, not of the Dnscache) goes directly. Else the process's proxy by `GETPROCPROXY` for a TCP connection to the first server's address and port (so a LAN server goes by "Proxy local addresses"; the other servers aren't checked), its "Proxy DNS" bit, its Zones by the name's Hosts Zones; the IOCTL's failure goes directly (a warning once till a success): the driver's failure doesn't fail all names. Each such query's IOCTL restarts the driver log's async read, as `writeHostIps()`.
- The proxy's server and addresses are `ProxyManager::proxies()` (`proxiesChanged`: `setProxy()` of the existing resolvers); a resolver of a proxy removed or without "Proxy DNS" is deleted with its queries (the Dnscache retries them). A proxy not in the list (removed since the driver's conf) gets `REFUSED`.
- `StatusProxyDnsNoServers` (a receiving error, the last one shown): the forwarder runs, a proxy takes the DNS queries, but `dns/servers` are empty or not plain: the queries go directly.
- A loop through a local proxy: `checkLoopQuery()` asks the proxies' resolvers too.
- No `Fort::` services in the router: `DnsManager::setupProxyRouter()` sets its `Funcs` (the DNS proxies' mask, the proxies' masks and servers, the process's proxy by `GETPROCPROXY`, the listener's state) and connects the listener's events, flushes and the conf's signals to it.

**Known limitations** (accepted): the Dnscache merges a query of the same name and type asked by several processes while the first one's answer waits (B gets no 3010 of its own) and caches the answers (`SERVFAIL`, `NXDOMAIN` without SOA and `NOERROR` without records for 3–7 s; `REFUSED` isn't cached), so another process may get the answer resolved for the first one, directly or through its proxy. No name leaks (it was asked by the first query already); only the answer's source changes: a CDN's answer of another region, or a name resolvable only through the proxy answered `NXDOMAIN` directly (with a SOA: cached up to the Dnscache's `MaxNegativeCacheTtl`). Answers through a proxy keep their TTLs (no TTL 0 against the cache). Without `ClientPID` (Windows 10) the process of an ambiguous 3006 is the proxied one: the ambiguity errs towards the proxy only.
