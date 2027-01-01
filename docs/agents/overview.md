# Overview window

The Overview window (`form/overview/`, `WindowOverview`, `-c window show overview`, the first item of the tray's Statistics menu; no hot key) shows the firewall's state and the problems needing the user's attention, so the user needn't open the other windows to find them. It's dockable, docked by default and opened with the Main window at first (`main-window.md`), and `WindowPasswordProtected`. It only shows: opening it doesn't clear the tray's alert, and nothing is decided for the user.

The state and the problems are two cards (`createCard()` in `overviewwindow.cpp`): a `StyledPanel` frame filled by the palette's `Base`, so the list inside is frameless, without the grid, the rows' numbers and the alternating colors.

## State

`FirewallStateView` (`form/controls/`) builds the rows of the name, icon and value: the Filter, Driver, Scenario (hidden while there is one only), Filter Mode and Block Traffic. It's shared with the tray's tool tip (`TrayStatusWindow`), which adds its own rows by `addRow()` and `addSeparator()` (Snooze Alerts, My IP). It has no connections: the owner calls `updateState()`, the tool tip on its showing, the Overview window on the signals of `ConfManager`, `DriverManager` and `ScenarioListModel`, and on the language's change. The Overview window makes the names' font normal and the rows sparser by `setNamesWeight()` and `setRowsSpacing()`.

## Problems

`OverviewModel` lists the `ProblemItem`s {type, severity, Zone's ID, text}. Any signal of the managers calls `resetLater()`, then `reset()` collects all the items anew by the `add*Item()` functions, in the order of the types. The model is reset only when the items differ, so the current row stays otherwise. A new problem: its `ProblemItem::Type`, `add*Item()`, the manager's signals in a `setup*Manager()`, and its window in `OverviewController::activateItem()`.

| Type | Shown while | A double click or Enter opens |
|---|---|---|
| `TypeDriver` (error) | the driver isn't opened or has an error | Installation |
| `TypeFilter` (error) | Filter Enabled is off | Options ▸ Options |
| `TypeDns` | the DNS Forwarder's status is an error; the text is the DNS page's warning (`DnsPage::forwarderWarningText()`) | Options ▸ DNS |
| `TypeZone`, a row per Zone | an enabled Zone's last update failed (`Zone::isUpdateFailed()`); the text has the last success's time | Zones, the Zone selected (`WindowManager::showZonesWindowZone()`) |
| `TypeAlerts`, one row with the count | there are programs which the tray alerts of (`alertedAppIds(/*onlyAsked=*/true)`) | Alert Program |

- A Zone never run isn't a problem. A Block Zone which isn't loaded may give two rows, the DNS Forwarder's and the Zone's.
- The programs with paused connections but without an alert aren't shown.
- A long text (the DNS's one) is elided in the list and shown whole in its tool tip.
- Without problems the list is replaced by the "No problems" page of the `QStackedWidget`, which keeps the focus in the window.

The tests: `ConfTest/tst_overviewmodel.h`, by the client's managers (`*Rpc`), whose states are set by `updateState()`.
