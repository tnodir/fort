# AGENTS.md

## Project

Fort Firewall — a Windows firewall of a Qt 6 (C++20, widgets) user-mode application and its own WFP kernel driver (`fortfw.sys`, C). Windows 7 and later; targets are `win7` (x86/x64), `win10` (x64) and `win10-arm64`.

Sources live under `src/`. Build trees (`build/build-*/`), binaries and `*.qm` files are git-ignored.

The details of single areas are in `docs/agents/*.md`, each named below where its area is: read one before working on its area. Put a new area's details (more than a paragraph) there too, with a pointer here: this file is read on every request.

## Build

qmake + MSVC (jom), one out-of-source build dir per target; the driver by MSBuild + WDK (or an EWDK). How to build, run the tests, the debug build, `scripts\make\`, translations and installers: read `docs/agents/build.md` before building.

- Qt is a **custom static build** of `qtbase` only, `-release`, with many features disabled: no Qt SQL, QPrinter, QDial, QUndoStack, QMimeDatabase, OpenGL, Qt Quick/QML, Charts — draw with QPainter or Graphics View (`QGraphicsView`/`QGraphicsScene`). The release builds (the driver's too) define `NDEBUG`: `assert()` isn't compiled at all, so a typo inside one goes unnoticed.
- `ui/` builds the static lib `FortFirewallUILib`, linked by `ui_bin/` (`FortFirewall.exe`) and the tests. **New .cpp/.h files must be added explicitly to `SOURCES`/`HEADERS` in `src/ui/FortFirewallUI.pro`**; the DNS forwarder's ones (`src/dns/dns/`, the lib `FortFirewallDnsLib`: only Qt Core/Network and `driver/common`) to `src/dns/FortFirewallDns.pro`.
- The `win7` builds define `FORT_WIN7_COMPAT`: call a Windows 10-only API directly under `#if !defined(FORT_WIN7_COMPAT)`, with a fallback for Windows 7 (cf. `NativeWindowUtil::smallIconSize()`).
- `fortdrv.vcxproj` compiles **only `fortdrv_amalg.c`** (it `#include`s every driver .c): a new driver source file goes there *and* to `FortFirewallDriver.pro`. In the amalgamation `FORT_API` is `static` (`driver/common/common.h`), so a function called from another driver .c needs `FORT_API` and a prototype in its header; the user-mode driver test app (`FortFirewallDriver.pro`, `driver/test/tst_*.c`) compiles each .c separately and catches a missing one.
- Never run two builds of the same build dir in parallel (a shell `jom` and Qt Creator's, or two shell ones).

### Tests

GoogleTest/GoogleMock (`GOOGLETEST_DIR`, else the test subprojects are skipped silently), the suites in `src/tests/`. Each `tst_*.h` is included from the suite's `tst_main.cpp` and must also be listed in the suite's `.pro`. Run a test executable with its build folder as the current directory (`UtilTest` writes `zones/` there). `LogReaderTest` needs the loaded kernel driver: run it only manually from a console, never as part of an automated test run.

- Never wait by the wall clock (`Sleep()`, `QThread::sleep()`, `Start-Sleep` in the VM scripts) for a result: wait for a state or an event the code under test must produce, or for the answer to a later command proving the earlier one was processed. An absence ("no error is reported") is checked after an event guaranteed to come after the moment in question; where there is none, skip the check and say why.
- Don't raise a shared timeout to make one flaky test pass: fix the test.
- An assertion that can't fail is worse than none: before claiming a test covers a fix, disable the fix and see the test fail.

### Testing the real driver (test-mode VM)

- Read `docs/agents/vm-testing.md` before testing on a machine: test signing, installing the plain `fortfw.sys` and the service with demand start, the LAN access, the control CLI's smoke test.
- Run a built `FortFirewall.exe` only on such a machine, not where Fort is installed and running: one instance per session is allowed (the `APP_BASE` mutex), so a second one only shows the running instance's window and exits, and a `-c` command controls the installed firewall. Stop the processes you started by their PID, never by the name (`taskkill /im`, `Stop-Process -Name`): the installed Fort's processes have the same one.

### Translations & installer

The terms' translations are in the wiki's glossary (`https://github.com/tnodir/fort.wiki`, its local path is in `CLAUDE.local.md`; `i18n/Glossary.md` with the terms' meaning and rules, `i18n/Glossary-<lang>.md` per language): translate a `.ts` by its terms and style. Don't change a glossary's term silently: propose the change, then update the language's page and all the term's strings of the `.ts` together.

The installer (Inno Setup 7, `deploy/FortFirewall.iss`: the architectures, the file names' suffixes, the 64-bit install mode, the auto-update's parameters, `SuppressibleMsgBox()`, the `.isl` files' code pages): read `docs/agents/installer.md` before changing it.

## Architecture

### Process roles

One executable, several roles selected by command line / settings (`FortSettings`, `src/ui_bin/main.cpp`):

- **Service** (`isService()`) — runs as a Windows service, owns the driver and the databases, no GUI (`WindowManagerFake`).
- **UI client** — the tray/GUI process. When a service is present (`hasService()`) it is *not* master.
- **Control client** (`hasControlCommand()`) — a short-lived process that forwards a CLI command to the running instance and exits.

`isMaster() == !hasService() || isService()` decides which implementations get registered.

### IoC container + RPC mirroring

`IocContainer` (`src/ui/util/ioc/`, `Fort::dependency<T>()`), `setupServices()` in `src/ui/fortmanager.cpp` (a master's real managers, a client's `*Rpc` ones of `src/ui/rpc/`), the IPC and the control commands (`src/ui/control/`): read `docs/agents/ioc-rpc.md` before adding a service, a control command or a manager method a client can invoke (**it needs its `…Rpc` override and a `Control::Command` entry**).

### Configuration pipeline (UI → driver)

The conf model (`src/ui/conf/`, `ConfManager`, the `Conf*Manager`s), its serialization (`confbuffer.cpp`, `confutil.cpp`) into `fortconf.h` by the `FORT_IOCTL_*` codes, the shared `src/driver/common/` (**changing its layout, the IOCTL set or the log records needs both sides and a `DRIVER_VERSION` bump**), the Groups and Speed Limits, the Global Before/After Apps rules: read `docs/agents/conf-pipeline.md` before changing them.

The IP Addresses tab's `AddressGroup`s, a Program's Network Filters and Rules (`app.filters_text`, `FilterLine`, `app_rule`, the Rules tab), the Time Periods and the Hosts Zones with the `host()` filter (`HostRange`, `ADDHOSTIPS`): read `docs/agents/conf-model.md` before changing them.

The DNS forwarder (`DnsManager`, `src/dns/`, the NRPT, the Block Zones, DNS over HTTPS/HTTP/3, the providers, `HostZonesDb`) and the Connections' host names (`DnsClientManager`): read `docs/agents/dns.md` before changing them.

Ask to Connect (`fortpkt_pending.c`, `PendingConnManager`, the Paused Connections and Alert Program windows, the `*PENDING`/`ALLOWPROC` IOCTLs) and the initial Auto-Learn mode (`autoLearnSeconds`): read `docs/agents/ask-to-connect.md` before changing them.

The rule types (`Rule::ruleTypeBit()`) and the default Preset Rules (`ui/conf/rule/presets.json`, `PresetRulesManager`, `rule.preset_code`): read `docs/agents/preset-rules.md` before changing them.

### Databases

No Qt SQL: `SqliteDb`/`SqliteStmt`/`DbQuery` (`src/ui/3rdparty/sqlite/`), a DB per area with its `.sql` migrations, the transactions (only by `SqliteDb`'s functions): read `docs/agents/databases.md` before working with a DB.

### Driver internals (`src/driver/`)

The driver's files and the ALE callout's decision of a connection (`fort_callout_ale_check_conf()`, `common/fortconf_conn.c` shared with the UI's Filter Simulator, the Zones callback's spin lock, the System's packets given to a program): read `docs/agents/driver-internals.md` before changing the driver.

Traffic accounting and the WFP provider (`log_stat`, the flows' contexts, Fort's sublayer, the reauth transaction, `fort_prov_reregister()`), the flows' log (CONN, FLOW_TRAF, FLOW_CLOSED) and the System event log's errors (`TRACE()`, `forttrace.c`, `driver/evt/fortevt.mc`): read `docs/agents/driver.md` before changing or debugging them.

### UI layer

The forms' window + controller pairs (`form/`), the models (`model/`), the workers (`util/worker/`), `WindowManager`'s windows and boxes, the windows' lifetimes (`Qt::WA_DeleteOnClose`, `FormPointer`), the Options window's working copy of the conf: read `docs/agents/ui-layer.md` before changing a window.

The Main window (`form/main/`, its docked `PanelDock`s and their saved layout): read `docs/agents/main-window.md` before changing it or a dockable window's header, shortcuts or geometry.

The Activity window (`form/activity/`, `ActivityTreeModel` on `ActivityManager`'s DB): read `docs/agents/activity.md` before changing it.

The traffic graphs (`form/graph/`, `GraphPlot` on a `QGraphicsView`; the taskbar's graphs, `TaskbarHost`): read `docs/agents/traffic-graph.md` before changing them.

The report archive (`report/`, `ReportBuilder`, `ReportManager`): read `docs/agents/report.md` before changing it.

## Conventions

- Format with `src/_clang-format` (WebKit-based Qt style, 100 columns, `PointerBindsToType: false`, braces on their own line after functions/classes only).
- Keep the UI compatible with Qt 6.1: guard newer APIs with `#if QT_VERSION >= QT_VERSION_CHECK(…)` (e.g. no `QFlags::toInt()`).
- Keep the code clean of CodeScene's Code Health issues: a function's cyclomatic complexity 9+, 5+ arguments, 2+ `&&`/`||` in a condition, a Bumpy Road (2+ bodies with nested conditionals), 70+ lines; a file's 1000+ lines; a pair of a file's near-identical functions of 10+ lines. Check the changed files by `python <dev-tools>/codescene/cc-check.py --changed --if-braces` (`<dev-tools>`: a clone of `https://github.com/tnodir/dev-tools`, its local path is in `CLAUDE.local.md`; before committing). Read `docs/agents/codescene.md` before splitting a function or a file for them.
- Optimize the design first, not the size of the diff: refactor the existing code when the change needs it rather than fitting the change around it. Before reporting a change done, review its diff for near-copies, names whose meaning the change narrowed and asymmetries with the existing counterpart, and propose the improvements, not only the minimal change.
- Adding a counterpart of an existing concept (Allow for Block, inbound for outbound), make it symmetrical: its own enum value, log reason, text and icon; rename the existing one if the change narrows its meaning (cf. `FORT_CONN_REASON_IP_BLOCK_INET` / `IP_ALLOW_INET`). A stored enum's values stay: append the new one before its `*_COUNT`.
- Build on the existing code instead of duplicating it: reuse or split an existing function rather than adding a near-copy, and work with the existing parsers' objects (e.g. `RuleTextParser`'s `RuleFilter`s, the `ValueRange`s) rather than adding own enums, name tables or value structs for the same data; extend the existing class a little if needed. Before writing a generic helper, grep `form/controls/controlutil.h` and `util/*util.h` for one doing the same. When a utility class wraps one side of an API, add the counterpart there instead of calling the API directly (cf. `GuiUtil::getClipboardText()`). Follow the file's own idiom for a repeated call: a form showing error boxes from several places calls them through its anonymous namespace's `showErrorMessage()` (cf. `RulesController`).
- Keep a value apart from its processing: when a class mixes copyable data with a non-copyable or stateful helper, split the data into a light value class held by a member of the processing class (cf. `FilterLineText` in `FilterLine`). Pass it by `const &` and create the processing object locally; don't work around the mix with `mutable` members, copies or rvalue-reference parameters.
- Make a window's or model's variant a derived class rather than a mode flag inside it (cf. `ProgramAlertWindow` of `ProgramEditDialog`): read `docs/agents/ui-layer.md`'s "Variants" before adding one.
- Extract a group of controls repeated in a form into a widget class in the form's subfolder (cf. `AddressesArea`), with signals for the user's edits only (a value set by the code under a `QSignalBlocker`), rather than the form's helpers taking getter/setter `std::function`s. Check the history for a removed class of the same role before writing a new one.
- Order a class's or struct's data members by ascending size: `bool`s and other 1-byte ones first (check an enum's underlying type: many are `: qint8`), then `quint16`, 32-bit ints/enums, pointers, objects.
- Keep a field in the same place in all the lists repeating it: the struct, the DB table's columns, the SQL's `SELECT`/`INSERT` and the row's filling, an RPC's variant list, the header's declarations and the .cpp's definitions. Add a new field next to its kin, not at a list's end (cf. `terminated` after `alerted` in `Conn` and all its lists).
- Put the activating one of paired functions first, in the header and in the .cpp alike: start → stop, open → close, enable → disable, show → hide, setUp → tearDown.
- Wrap an `if` body in braces, unless it is a simple jump: `return;`, a return of a constant or a plain local variable, `continue;`, `break;`. The blank line after the `{` of an `if` with a multi-line condition comes from clang-format: don't add or remove it by hand.
- Order the includes by groups separated by a blank line: the file's own header (in a .cpp), the Qt ones, the standard library's, then the project's ones.
- Declare a constant in an anonymous `namespace { }` as `inline constexpr`; function-local constants stay plain `constexpr`.
- Don't keep a pointer to a member function in a field of a constant table's struct: MSVC 19.51 lays it out wrong for a class with multiple inheritance (a crash). Use a captureless lambda (cf. `windowShows` in `controlcommandwindow.cpp`).
- Keep a form's code in the order of its controls: the members in the header, their creation in the `setup*Layout()` functions and their lines in `initialize()`, `retranslateUi()`, `fill*()`. Moving a control on the form moves all of them.
- Don't show a control before it has a parent: a control of a `setup*Layout()`'s `QLayout` is parentless till the layout is set on a widget, and its `setVisible(true)`/`show()` flashes it as a top-level window. Hiding it before is fine. A visibility update run at the setup makes its first call after the layout is set (cf. `ProgramsWindow::updateSortStateCounts()`).
- Comment only what isn't evident from the code. Don't describe the change being made in the source, nor leave notes for the reviewer or issue numbers; a workaround for another product's bug names it. When editing an existing comment, keep its wording close to the original.
- Implement the requested UI behavior only: ask before adding a convenience nobody asked for (switching tabs, moving the focus or selection, enabling/disabling controls by other state, guessed defaults), even if it seems obvious; mention it as an option instead.
- Commit subjects are prefixed by area: `UI:`, `Driver:`, `Tests:`, `Deploy:`, `Installer:`, `README:` — e.g. `UI: ConfManager: Refactor save()`.
- `ChangeLog` is maintained by hand at release time; don't edit it in feature commits.
- App version lives in `src/version/fort_version.h` (`APP_VERSION_*` and `DRIVER_VERSION`).
