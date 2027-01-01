# AGENTS.md

## Project

Fort Firewall — a Windows firewall of a Qt 6 (C++20, widgets) user-mode application and its own WFP kernel driver (`fortfw.sys`, C). Windows 7 and later; targets are `win7` (x86/x64), `win10` (x64) and `win10-arm64`. Sources live under `src/`; build trees (`build/build-*/`), binaries and `*.qm` files are git-ignored.

The details of single areas are in `docs/agents/*.md`, each named below: read the area's one before working on it. Put a new area's details (more than a paragraph) there too, with a pointer here: this file is read on every request.

## Build

qmake + MSVC (jom), one out-of-source build dir per target; the driver by MSBuild + WDK (or an EWDK). Building, the tests (GoogleTest, `src/tests/`; writing one), the debug build, `scripts\make\`, translations, installers: read `docs/agents/build.md` before building or writing a test.

- Qt is a **custom static build** of `qtbase` only, `-release`, with many features disabled: no Qt SQL, QPrinter, QDial, QUndoStack, QMimeDatabase, OpenGL, Qt Quick/QML, Charts — draw with QPainter or Graphics View. The release builds (the driver's too) define `NDEBUG`: `assert()` isn't compiled at all, so a typo inside one goes unnoticed.
- `ui/` builds the static lib `FortFirewallUILib`, linked by `ui_bin/` (`FortFirewall.exe`) and the tests. **New .cpp/.h files must be added explicitly to `SOURCES`/`HEADERS` in `src/ui/FortFirewallUI.pro`**; the DNS forwarder's ones (`src/dns/dns/`) to `src/dns/FortFirewallDns.pro`. A new driver source file: `docs/agents/driver-internals.md`'s "Files".
- The `win7` builds define `FORT_WIN7_COMPAT`: call a Windows 10-only API under `#if !defined(FORT_WIN7_COMPAT)`, with a fallback for Windows 7 (cf. `NativeWindowUtil::smallIconSize()`).
- Never run two builds of the same build dir in parallel (a shell `jom` and Qt Creator's, or two shell ones).

Testing the real driver on a test-mode machine: read `docs/agents/vm-testing.md` first. Run a built `FortFirewall.exe` only there, not where Fort is installed and running: one instance per session is allowed, so a second one only shows the running instance's window and exits, and a `-c` command controls the installed firewall. Stop the processes you started by their PID, never by the name: the installed Fort's processes have the same one.

Translations: translate a `.ts` by the terms and style of the wiki's glossary (`https://github.com/tnodir/fort.wiki`, its local path is in `CLAUDE.local.md`; `i18n/Glossary.md`, `i18n/Glossary-<lang>.md`). Don't change a glossary's term silently: propose the change, then update the language's page and all the term's strings of the `.ts` together. The installer (Inno Setup 7, `deploy/FortFirewall.iss`): read `docs/agents/installer.md` before changing it.

## Architecture

One executable, several roles (`FortSettings`, `src/ui_bin/main.cpp`): the **service** (`isService()`: owns the driver and the databases, no GUI), the **UI client** (the tray/GUI process; not master when a service is present, `hasService()`), the **control client** (`hasControlCommand()`: forwards a CLI command to the running instance and exits; `FortCtl.exe` of `src/fortctl/` starts it for a console). `isMaster() == !hasService() || isService()` decides which implementations get registered.

Read the area's `docs/agents/` file before changing it:

- `ioc-rpc.md` — `IocContainer` (`Fort::dependency<T>()`), `setupServices()` in `fortmanager.cpp`, the client's `*Rpc` managers (`src/ui/rpc/`), the IPC, the control commands (`src/ui/control/`), their errors, `--json` and help, `FortCtl`. **A manager method a client can invoke needs its `…Rpc` override and a `Control::Command` entry.**
- `conf-pipeline.md` — the conf model (`src/ui/conf/`, `ConfManager`, the `Conf*Manager`s), its serialization into `fortconf.h` (`confbuffer.cpp`, `confutil.cpp`) by the `FORT_IOCTL_*` codes, the shared `src/driver/common/`, the Groups and Speed Limits, the Global Before/After Apps rules. **Changing `driver/common`'s layout, the IOCTL set or the log records needs both sides and a `DRIVER_VERSION` bump: once per release, in the release's first commit changing them, by the maintainer's request only (say it's needed unless it's bumped since the last release tag; don't bump it yourself).**
- `conf-model.md` — the IP Addresses' `AddressGroup`s, a Program's Network Filters and Rules (`app.filters_text`, `FilterLine`, `app_rule`, the Rules tab), the Time Periods, the Hosts Zones with the `host()` filter (`HostRange`, `ADDHOSTIPS`).
- `dns.md` — the DNS forwarder (`DnsManager`, `src/dns/`, the NRPT, the Block Zones, DNS over HTTPS/HTTP/3, the providers, `HostZonesDb`), the Connections' host names (`DnsClientManager`), the queries' processes by ETW (`DnsQueryProcessMatcher`).
- `ask-to-connect.md` — Ask to Connect (`fortpkt_pending.c`, `PendingConnManager`, the Paused Connections and Alert Program windows, the suspicious file's warning, the `*PENDING`/`ALLOWPROC` IOCTLs), the initial Auto-Learn mode (`autoLearnSeconds`).
- `proxy.md` — the per-program proxy (`fortcout_redir.c`, the proxied and relay's connections at ALE auth, the relay lib `src/proxy/`, `ProxyManager`, `ConfProxyManager`, the Default proxy, the Proxies window).
- `bind.md` — the Programs bound to a network interface (`fortcout_bind.c`, `fortconf_bind.c`, `ConfBindManager`, `NetAdapter`, the Interfaces window).
- `scenarios.md` — the Scenarios (the settings' values switched at once: `Scenario`, `ConfScenarioManager`, the `scenario` table and command, their window and tray menu).
- `publisher.md` — Programs by publisher (`publisher`, `app.publisher_id`, the trusted publishers and their window, the file snapshot, `AppFileManager`, `AppSignUtil`, `PROC_SIGN`/`SETPROCPUBLISHER`, the `APP_PUBLISHER_MISMATCH`/`APP_FILE_CHANGED` reasons, the Filter Simulator's file check).
- `virustotal.md` — the file's check by VirusTotal (`virustotal/`, `VirusTotalManager`, its cache and limiter, the API key, `VirusTotalField`, the Programs' column).
- `preset-rules.md` — the rule types (`Rule::ruleTypeBit()`), the default Preset Rules (`presets.json`, `PresetRulesManager`, `rule.preset_code`).
- `databases.md` — no Qt SQL: `SqliteDb`/`SqliteStmt`/`DbQuery` (`src/ui/3rdparty/sqlite/`), a DB per area with its `.sql` migrations, the transactions only by `SqliteDb`'s functions; the service's profile folder writable by the administrators only (`FileSecurityUtil`).
- `driver-internals.md` — the driver's files, the ALE callout's decision (`fort_callout_ale_check_conf()`, `common/fortconf_conn.c` shared with the Filter Simulator), the Zones callback's spin lock, the System's packets given to a program.
- `driver.md` — traffic accounting and the WFP provider (`log_stat`, the flows' contexts, Fort's sublayer, the reauth transaction, `fort_prov_reregister()`), the flows' log, the System event log's errors (`TRACE()`, `forttrace.c`, `fortevt.mc`).
- `ui-layer.md` — the forms (window + controller, `form/`), the models, the workers, `WindowManager`'s windows and boxes, the windows' lifetimes, the variants, the Options window's working copy of the conf, the Setup Wizard, a form's code conventions.
- `main-window.md` — the Main window (`form/main/`, its docked `PanelDock`s and saved layout), a dockable window's header, shortcuts or geometry.
- `overview.md` — the Overview window (`form/overview/`, `OverviewModel`'s problems, `FirewallStateView` shared with the tray's tool tip).
- `activity.md` — the Activity window (`form/activity/`, `ActivityTreeModel` on `ActivityManager`'s DB).
- `conn-history.md` — the Connections History (`ConnTrafManager`, `stat/migrations/conn_traf/`, the limits and the clearing, the connections lost by a restart; `HistoryModel`, `ConnHistoryModel`, `TrafHistoryModel`; `ConnHistoryWindow`).
- `traffic-graph.md` — the traffic graphs (`form/graph/`, `GraphPlot`; the taskbar's graphs, `TaskbarHost`; the Traffic window's graph, `GraphPeriodPlot`, `TrafficGraph`; the Connections History's one, `TrafHistoryGraph`).
- `report.md` — the report archive (`report/`, `ReportBuilder`, `ReportManager`).

## Conventions

- Format with `src/_clang-format` (WebKit-based Qt style, 100 columns, `PointerBindsToType: false`, braces on their own line after functions/classes only).
- Keep the UI compatible with Qt 6.1: guard newer APIs with `#if QT_VERSION >= QT_VERSION_CHECK(…)` (e.g. no `QFlags::toInt()`).
- Keep the code clean of CodeScene's Code Health issues: a function's cyclomatic complexity 9+, 5+ arguments, 2+ `&&`/`||` in a condition, a Bumpy Road (2+ bodies with nested conditionals), 4+ nested conditionals/loops, 70+ lines; a file's 1000+ lines; a pair of a file's near-identical functions of 10+ lines. Check the changed files by `python <dev-tools>/codescene/cc-check.py --changed --if-braces` (`<dev-tools>`: a clone of `https://github.com/tnodir/dev-tools`, its local path is in `CLAUDE.local.md`) before committing. Read `docs/agents/codescene.md` before splitting a function or a file for them.
- Optimize the design first, not the size of the diff: refactor the existing code when the change needs it. Before reporting a change done, review its diff for near-copies, names whose meaning the change narrowed and asymmetries with the existing counterpart, and propose the improvements, not only the minimal change.
- Before the code of a new feature, show the user a short data scheme: which field lives in which type and who fills it. Before committing, answer for each new wrapper struct, parallel hash (id → property) or `isX(row)` method why it isn't a field of the existing type: a property stored with the object belongs to it, even if only one of its sources has it (cf. `Conn::appAsked`).
- Adding a counterpart of an existing concept (Allow for Block, inbound for outbound), make it symmetrical: its own enum value, log reason, text and icon; rename the existing one if the change narrows its meaning (cf. `FORT_CONN_REASON_IP_BLOCK_INET` / `IP_ALLOW_INET`). A stored enum's values stay: append the new one before its `*_COUNT`.
- Build on the existing code: reuse or split an existing function rather than adding a near-copy, and work with the existing parsers' objects (e.g. `RuleTextParser`'s `RuleFilter`s, the `ValueRange`s) rather than own enums, name tables or value structs for the same data. Before writing a generic helper, grep `form/controls/controlutil.h`, `form/controls/menuutil.h` and `util/*util.h` for one. When a utility class wraps one side of an API, add the counterpart there instead of calling the API directly (cf. `GuiUtil::getClipboardText()`). Follow the file's own idiom for a repeated call (cf. `RulesController`'s `showErrorMessage()`).
- Keep a value apart from its processing: when a class mixes copyable data with a non-copyable or stateful helper, split the data into a light value class held by a member of the processing class (cf. `FilterLineText` in `FilterLine`). Pass it by `const &` and create the processing object locally; don't work around the mix with `mutable` members, copies or rvalue-reference parameters.
- Order a class's or struct's data members by ascending size: `bool`s and other 1-byte ones first (check an enum's underlying type: many are `: qint8`), then `quint16`, 32-bit ints/enums, pointers, objects.
- Keep a field in the same place in all the lists repeating it: the struct, the DB table's columns, the SQL's `SELECT`/`INSERT` and the row's filling, an RPC's variant list, the header's declarations and the .cpp's definitions. Add a new field next to its kin, not at a list's end.
- Put the activating one of paired functions first, in the header and in the .cpp alike: start → stop, open → close, enable → disable, show → hide, setUp → tearDown.
- Wrap an `if` body in braces, unless it is a simple jump: `return;`, a return of a constant or a plain local variable, `continue;`, `break;`. The blank line after the `{` of an `if` with a multi-line condition comes from clang-format: don't add or remove it by hand.
- Order the includes by groups separated by a blank line: the file's own header (in a .cpp), the Qt ones, the standard library's, then the project's ones.
- Declare a constant in an anonymous `namespace { }` as `inline constexpr`; function-local constants stay plain `constexpr`.
- Don't keep a pointer to a member function in a field of a constant table's struct: MSVC 19.51 lays it out wrong for a class with multiple inheritance (a crash). Use a captureless lambda (cf. `windowShows` in `controlcommandwindow.cpp`).
- Comment only what isn't evident from the code. Don't describe the change being made in the source, nor leave notes for the reviewer or issue numbers; a workaround for another product's bug names it. When editing an existing comment, keep its wording close to the original.
- Implement the requested UI behavior only: ask before adding a convenience nobody asked for (switching tabs, moving the focus or selection, enabling/disabling controls by other state, guessed defaults), even if it seems obvious; mention it as an option instead.
- Commit subjects are prefixed by area: `UI:`, `Driver:`, `Tests:`, `Deploy:`, `Installer:`, `README:` — e.g. `UI: ConfManager: Refactor save()`.
- `deploy/data/AGENTS.md` is the installed guide for the users' AI agents, not instructions of this repository. A change of the order of the driver's checks (`common/fortconf_conn.c`, the ALE callout) changes its "How Fort decides" in the same commit; so does a change of the command line that it describes.
- `ChangeLog` is maintained by hand at release time; don't edit it in feature commits.
- App version lives in `src/version/fort_version.h` (`APP_VERSION_*` and `DRIVER_VERSION`).
