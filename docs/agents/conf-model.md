# Configuration model details

The DNS forwarder, the Hosts Zones' DB and the Connections' host names: `dns.md`.

## IP Addresses

The tab's lists are the two `AddressGroup`s (`FirewallConf::addressGroups()`; the driver's `FORT_CONF_ADDR_GROUP`s, checked by `fort_conf_conn_filter_flags_filtered()`):

- `lanAddressGroup()`'s exclude list is the "Local Network Addresses": a remote address not included by it is LAN (`conn->is_local_net`);
- `inetAddressGroup()`'s exclude list is the "Block Addresses" (`FORT_CONN_REASON_IP_BLOCK_INET`), its include list the "Allow Addresses" (for any program, after the blocked ones: `FORT_CONN_REASON_IP_ALLOW_INET`; as with the Filter Disabled, `fort_conf_conn_flags_filtered()` returns FALSE, so the App's check collects its traffic and logs a new App).

The UI doesn't show the Include/Exclude All flags: the DB migration to v68 set the second group's Include All and cleared its old hidden "Include" list; the other flags stay as the old UI set them (the first one's Include All may be unset). `AddressesPage` shows each list by an `AddressesArea` (`form/opt/pages/addresses/`) of its `FirewallConf::AddressList` (`addressListZones()`/`addressListText()`, also naming the list in a parse error).

## A Program's Network Filters and Rules

The Network Filters are rule text lines in `app.filters_text`, edited by `FilterEditDialog` (`form/rule/`; also used by the Edit Rule dialog to append a line to the Rule's text):

- Its fields build the line by `FilterLineText` (`util/conf/filterlinetext.h`: named sections, e.g. `IP(1.1.1.1):Port(80):Act(Block)`); `FilterLine` (`util/conf/filterline.h`) parses it by its `RuleTextParser` into the `RuleFilter`s filling the fields.
- The Host and Remote IP fields' lines are kept as written, with their `#` comments, on their own lines inside the brackets (`RuleFilter::valuesText`, `FilterLine::valuesLines()`); a field of comments only is no filter (shown empty, dropped on saving).
- The fields show the parsed values quoted back as needed (`FilterLine::joinValues()` by `FilterLineText::valueText()`: not of `RuleTextParser::isPlainValue()`'s symbols), so the text → fields → text keeps them; a `#` in quotes is no comment (`FilterLineText::isValuesLines()`).
- A connection's `Conn` gives the line for the Connections windows' "Add Filter" and "Copy as Filter"; "Add Filter" opens the Program's form on the Network Filters tab, a blocked Program's on the General tab till the filter is saved.
- The filters are separated by the `;` line (`"\n;\n"`, `ConfUtil::splitAppFilters()`/`joinAppFilters()`), as a filter may be multi-line: the parser takes `;` as a new line, so the whole text is a rule text. `FilterEditDialog` rejects a text with the `;` line or of several filters (`FilterLine::isSingleLine()`), and a pasted one with a filter its fields can't show, as they rebuild the text (`FilterLine::extraFilter()`: a nested list, `tcp()`/`udp()`, a repeated type; `isFieldFilter()`: e.g. `Zones()`, `=Port`, `!Act()`); `prog set-filters` takes a file's text as is (trimmed): without `;` lines it's one filter. The DB migration to v72 added the `;` lines.
- The Terminating Rule (Rules tab: `TerminatingRuleSelector`, as in the Edit Rule dialog; Allow, Block or Drop, with an alert) is the last line, after the `# Terminating` comment line, e.g. `Act(Block):Opt(Alert)`. `ConfUtil::parseAppFiltersText()`/`appFiltersText()` give the text's `Rule`; the Network Filters and Rules tabs each replace their part of the text.

The Program's Rules (App and Preset Rules) are `app.ruleSet`: the conf DB's `app_rule` rows by `order_index` (read by `group_concat()`, `ConfUtil::parseRuleSetIds()`; a deleted Rule's rows are deleted), edited on the Rules tab (`ProgRulesPage`) by the Edit Rule dialog's Presets `RuleSetArea`. The DB migration to v71 moved the old single `app.rule_id` there.

The driver:

- gets them as a `FORT_CONF_RULE` (without zones and Time Period; its set is the Program's Rules) after the path in the app entry (`app_entry.rule_size`, so ADDAPP updates them); checks the filters, then the Rules, then the Terminating Rule (`FORT_CONN_REASON_PROGRAM_FILTER`, or `FORT_CONN_REASON_RULE` with the id of the set's deciding Rule);
- logs `conn->rule_id`, the top filtered Rule (the Program's, a Group's or a Global one); `conn->sub_rule_ids` lists its filtered sub-Rules down to the deepest, shown by the Filter Simulator as a chain;
- checks the rule without the conf's lock (`conn->app.rule`), so an exe entry with a rule is never changed in place nor freed before the conf (`fort_conf_ref_exe_free_entry()`); its set under the Rules' lock (`fort_devconf_app_rule_conn_filtered()`: a rule without a set doesn't lock);
- skips the filters and Rules of a Program with the Block or Kill Process action (its Network Filters and Rules tabs are disabled). A filter saved for it from "Add Filter" (`ProgMainPage::onFilterSaved()`) switches the form to Allow with the blocking Terminating Rule;
- checks the Program's other settings first (`fort_conf_conn_app_filtered()`): its Groups' Rules and Zones may allow more than the filters; they, Block In/Out, Block Internet, Block LAN (not the loopback) and a disabled Group may block a filter's address.
- gets the filters' data aligned by 2 bytes for their UINT16s and WCHARs (`FORT_CONF_RULE_FILTER_ALIGN`: `ConfBuffer::writeRuleFilterValues()` pads an odd protocol list).

## A network drive's paths

The driver names a network drive's file by its UNC path (`\\server\share\…`, `IoQueryFileDosDeviceName()`), so a Program saved as `Z:\…` never matches it. The mapping is of the user's logon session: only the user's processes see it, not the Service, nor an elevated one the drives mapped without the elevation and not remembered (`/persistent:no`).

- `FileUtil::networkPath()` converts the start of a path (`WNetGetConnectionW()`, which names a remembered drive not connected in this logon session too, with `ERROR_CONNECTION_UNAVAIL`; of a letter taken by a local drive it doesn't); called for a path chosen by Select File or dropped into the Programs window, and for the Filter Simulator window's program and inherited paths.
- The console client converts its arguments before posting them (`prepareClientArgs()`), so it works without the tray too: `simulate`'s program and `inherit=` paths, the path of `prog allow|block|kill|ask`. The other `prog` actions take the path as is, to find a Program already saved as `Z:\…`; `prog add`'s window shows the warning.
- A typed `Z:\…` isn't changed: `NetworkPathField` under the path field tells the network path to enter (of the first such line).
- Not converted: a path() filter's values, a `subst` drive, the Programs already saved.
- A process started before the driver has no file object from the notification, so its image's file is opened by its NT path. The driver can't open the user's file on an SMB share (`STATUS_ACCESS_DENIED`; a VMware shared folder's one opens): `GetImagePathNetworkName()` then makes the UNC path of `\Device\Mup\server\share\…` by `fort_path_mup_adjust()` (it checks the prefix of the lower case path). The connection's path is converted by `fort_path_drive_adjust()` alone, by the process's path being an UNC one. A mapped drive's process has the same plain path, without the `;LanmanRedirector\;Z:…\` parts (checked on Windows 7 and 11).

## The path() filter

`path(**\ssh.exe, **\tools\**)` (`FORT_RULE_FILTER_TYPE_PATH`; in the Program's, a Group's or a Global Rule) matches the path of the connection's process itself (`conn->real_path`), not of the Program found by it: a process of an inherited Program ("Rules inheritance") has its own image's path, a svchost service's process its service's name (`\svchost\<name>`), as the CONN logs them.

- The paths are parsed and normalized as the Programs' ones (`PathRange` by `ConfUtil::parseAppPath()` and `FileUtil::normalizePath()`: lower case, the drive's letter upper, `/` as `\`), without environment variables. Each `FORT_CONF_RULE_FILTER_PATH_ENTRY` has its length and type in a 2-byte header: an exact path and a prefix (`C:\tools\**` without its `**`) are compared by `fort_mem_eql()`, a wildcard pattern (with `*`/`?`, a leading `[`, or forced by `^`) by the driver's `wildmatch()`, as the wildcard Programs: `*` within a folder, `**` across folders.
- A value with spaces or the rule text's symbols (`:`, brackets, `,`, `#`…) is quoted, as in any filter's brackets: `path("C:\Program Files (x86)\App\*.exe", **\ssh.exe)`. The parser (`RuleTextParser::parseQuotedValue()`) takes the text up to the closing quote on the line as is, without escapes (a Windows path has no `"`); `RuleFilter::values` get it without the quotes, `valuesText` as written. An unclosed or empty quoted value, or a quote within a value, is "Unexpected end of value". The values outside the brackets (the default IP and port) take no quotes: they never need them, and `:` there separates the sections.
- The Filter Simulator's Program Path is the process's path (`FilterSimConn::appPath`), its Inherited From (`inheritAppPath`: `simulate`'s `inherit=`, a collected connection's inherited Program) finds the App instead (`FilterSimulator::simulate()`).

## Time Periods

Groups, Speed Limits and Rules may refer to a `TimePeriod` (`conf/timeperiod.h`, max 64: intervals of week days and time from/to) by `period_id`, applied while their `period_enabled` is set. `ConfTimePeriodManager` tracks their activity by minutes; for the Groups and Speed Limits it's folded into their enabled masks written to the driver (`writeGroupFlags()`/`writeSpeedLimitFlags()`). The driver checks a Rule's `period_id` (0: always) against the active Time Periods' mask, sent in `FORT_CONF_IO.periods` with `SETCONF` and updated by `SETPERIODS`.

## Hosts Zones

A Zone of the Hosts type (`host` in `conf/zone/types.json`, sources `host_text`, `host_file`) lists host names, parsed by `HostRange` (`util/net/`): `example.com` matches itself only, `*.example.com` its subdomains of any depth, `.example.com` both (kept as the two names); other masks are `HostPattern`s (`ads*.example.com`, `google.*`, `*telemetry*`: `*` is any characters of a label, the leading and trailing ones also any labels before/after), each checked for every name, so a list has at most `HostRange::patternNamesMax`. Names are case-insensitive, without the root's trailing dot; IDNs in Punycode (`QUrl::toAce()`).

A source with `subdomains` in `sources.json` (name lists, e.g. OISD; hosts files, e.g. StevenBlack, of the `hosts_file` type, whose pattern takes the name after the address but not the file's own `localhost`, `local`, `broadcasthost`, `ip6-…`, `0.0.0.0`) takes each name and `*.` wildcard as the `.` name, as such lists mean it: `HostRange::setWithSubdomains()` at the cache's loading (`TaskZoneDownloader::loadHosts()`), so the cache file doesn't depend on the flag.

`TaskZoneDownloader` keeps the normalized names in the cache file and gives the driver an empty address list, so the Zone is in `FORT_CONF_ZONES.mask`/`enabled_mask` like the others. Its addresses come at runtime by `ADDHOSTIPS` (`FORT_CONF_HOST_IPS`: a DNS answer's IPs with its TTL, from the DNS forwarder):

- The driver keeps them in `FORT_HOST_IPS` (`fortcnf_host.c`, max 65535 IPs; the expired ones are purged when it's full, at most once a minute: the purge walks all IPs under the lock). An IP has one expiration time for all its Zones.
- An expired IP isn't matched by a new connection, but is by an established one's reauthorization (`conn->is_reauth`, on any conf's change) for a day more (`FORT_HOST_IP_REAUTH_TIME`), as connections outlive the TTL; it's removed only then. An expired IP added again keeps its old Zones, for new connections too, till that.
- The ALE callout looks up the remote IP's Zones once into `conn->host_zones_mask`, checked by `fort_conf_zones_ip_included()` before the Zones' address lists (the Filter Simulator has no such IPs).
- `SETZONES` removes the IPs' Zones not in its mask, as a removed Zone's id can be reused (`FortManager` writes the Zones on `zoneRemoved`). The client's disconnect doesn't clear the IPs: they stay till their TTL, as the DNS clients' caches keep them.

## The host() filter

`host(example.com, *.cdn.net)` (`FORT_RULE_FILTER_TYPE_HOST`; names as in `HostRange`; an address type: `host(a.com):443` is its port) matches the remote IPs of its names' DNS answers, also of answers with a CNAME target or an HTTPS/SVCB TargetName listed by it.

- Each name as `HostRange::toList()` lists it (`*.example.org` of a `*.` wildcard or a `.` name; a pattern) has an id: the first 8 bytes of its SHA-256 (`HostRange::nameId()`; 0 is the Zones'), the same in any filter, after an edit of the filter's other names and after the service's restart. The driver's filter has the sorted ids (`FORT_CONF_RULE_FILTER_HOST`, `HostRange::nameIds()`), not the names. Collisions aren't checked: of n names the chance is about n²/2^65.
- The master's `ConfManager::hostRefs()` keeps the sets of names of the Rules' and the Programs' filters (`HostRefs::namesKey()`), collected by `ConfBuffer` (`setHostRefs()`) while writing the Rules (`SETRULES`), the Programs (`SETCONF`) or a Program (`ADDAPP`); the writes forget the sets neither has (`HostRefs::Source`; a Program's names and Zones are kept by its path, as the driver keeps the Programs: its `ADDAPP` replaces them, of its deletion too). Without references (validation, the Filter Simulator) the buffer collects into its own.
- `HostRefs::zonesMask()` has the Zones the driver's conf references: the address groups' and the Programs' Zones of `SETCONF`/`ADDAPP`, the Rules' of `SETRULES` (`HostRefs::addZones()`). A change of the filters or Zones emits `ConfManager::hostRefsChanged`; `HostRefs::addedNamesCount()` grows on a name no filter had.
- `ADDHOSTIPS` adds the IPs to the Zones and to the ids of the filters' names listing the answer's names (`FORT_CONF_HOST_IPS.name_n` ids before the IPs, by `HostMatcher`). `FORT_HOST_IPS` keeps a name's IP as an IP + `name_id` entry with its own expiration (an hour at least: `dns.md`'s "Upstream and ADDHOSTIPS"; the Zones' entry has id 0), hashed by the IP alone: the check (the connection's `host_ip_included` callback with `host_ip_ctx`, under the table's lock) walks the IP's entries in its bucket and looks up their ids in the filter's (`fort_conf_host_name_included()`).
- The IPs aren't cleared on the device's open: the restarted service's filters have the same ids, so a connection allowed by a filter keeps matching on the reauthorization, also after an edit of the filter's other names; a removed name's IPs stay unmatched till they expire.

The Filter Simulator doesn't know the names' addresses:

- `FilterSimulator` filters the connection again as if the remote IP were of all host() filters' names (`HostRefs::nameIds()` as `DriverCommon::ConnFilterConf::hostNameIds`) and Hosts Zones (`ZonesData::hostsMask` as `host_zones_mask`); a changed decision sets `FilterSimConn::hostDependent` (the window notes the driver's result may differ; `simulate` prints `hostDependent`). A `!host()` filter may keep the decision of both runs while the driver's differs.
- With a host name (`FilterSimConn::hostName`, Punycode; `simulate`'s `host=`) the IP is taken as the name's answer's: `DnsManager::matchName()` (while the forwarder receives the system's queries, else `HostNameNoForwarder`) gives the referenced Hosts Zones and filters' names listing it, or its Block Zones (`HostNameBlocked`: not filtered, the Block Zone as `act.zone_id`). The answer's CNAME targets and TargetNames aren't known: the window notes it. `simulate` prints `hostName` (`none`, `matched`, `blocked`, `noForwarder`).
- A Program with a publisher or a file snapshot needs the process's file's check: the simulator asks for the Service's answer for the path's file, unless overridden by `simulate`'s `publisher=<name>|none` (a publisher's name, case-insensitive) `fileChanged=0|1` and `fileUnverified=0|1` (the file can't be identified: the publisher and change are ignored), which print as `publisher` (id), `fileChanged`, `fileUnverified`, `fileChecked`, `fileUnknown` (not checked yet: looked up for a repeated simulation): `docs/agents/publisher.md`.
