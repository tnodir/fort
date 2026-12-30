# Scenarios

A Scenario is a set of the settings' values switched at once. There is always an active one; it can't be turned off, only switched to another. The default Scenario (`Scenario::DefaultId`) is never deleted.

## Data

`Scenario` (`conf/scenario.h`, the `scenario` table), up to `Scenario::MaxCount`:

- `flags`: the JSON of `FirewallConf::scenarioFlags()`: Filter Mode, Block Traffic, Filter Local Addresses and Network, Speed Limiter and Proxy Enabled. The keys are stored in the DB: renaming one needs a migration. The flags of one `FlagGroup` are written all together, else it's another mode. A key missing (a Scenario older than the flag): `fillScenario()` takes the current value, so the switch keeps it, and an edit of the Scenario (any field) saves the value of that time in it. Any `Scenario` in memory has all the flags: a temporary `FirewallConf` with `setScenarioFlags()` is enough to get its modes.
- `defaultProxy` (`proxy_all`, `proxy_id`) and `groupsOnMask` (the enabled Groups' bits) are columns, not JSON: their ids are reused, so an SQL query clears them.
- An empty name of the default Scenario is shown as the translated "Default" (`displayName()`). Edit and save `name`, not `displayName()`.

A value of a Scenario is a full copy, not a difference: a new one is a copy of the current settings, leaving saves all the current values, entering applies all the stored ones. So a common edit is to be repeated in each Scenario, and switching to a Scenario without blocking removes a quota's block.

The exception is the initial Auto-Learn (`IniOptions::isInitialAutoLearn()`: no `conf/autoLearnSeconds` by the user, `initialAutoLearnSeconds()` isn't 0): `newScenario()` and the row of the Scenario left by `switchScenario()` get Ask to Connect instead (`endInitialAutoLearn()`). Leaving the mode clears its default duration, so the Auto-Learn entered again would have no limit. The active Scenario is shown in Auto-Learn, as it is.

The programs' actions, the Speed Limits, the Block Zones, the IP addresses' lists and the other options aren't a part of a Scenario.

A new settings' value in a Scenario: its `FlagGroup` in `FirewallConf`, the key in `scenarioFlags()`/`setScenarioFlags()`, the dialog, the `scenario` command. A group of flags is required even if only the Options window changed them before: else its working copy of the conf writes back the previous Scenario's values on save, and a client doesn't get the new ones (`toPatchVariant()`).

## The active one

- `FirewallConf::scenarioId()`, stored in the ini with the flags (its own `FlagScenario` group); a missing one or without its row is the default Scenario (`resetMissingScenario()`). Only `ConfScenarioManager` changes it: `conf set` rejects the key, and the service ignores a client's one in `ConfManager::saveVariant()`.
- Its values are the current settings: the ini's flags and `app_group.enabled`. **The ones in its row are stale till it's left**, so read a Scenario only by `ConfScenarioManager`'s `loadScenarioById()`/`walkScenarios()`, which fill in the current ones.

## Switching

By the service, `ConfScenarioManager::switchScenario()`:

1. One transaction: the current values → the old Scenario's row, the new one's `groupsOnMask` → `app_group.enabled`. It fails: nothing is changed.
2. The flags, the Default proxy and the id → `Fort::conf()` and the ini (`ConfManager::saveFlags()`); the whole conf is written to the driver only if the Default proxy changed.
3. `groupUpdated` and the driver's Groups flags, only if the enabled Groups changed.

There is no signal of the switch: the active one is a part of the conf, so `ConfManager::confChanged` tells of it, after an import of a backup too.

The Change Time (`modTime`) is of the last change of the saved values: `updateScenario()` sets it, and a switch does for the left Scenario, only if the values to save differ from its row's (`loadScenarioRow()`, without the current ones). So the edits of the active Scenario by the Options or the tray get it on its leaving, and a switch without edits doesn't change it.

Choosing the active one does nothing. Deleting the active one switches to the default first. The manager only returns an error: the window, the tray and the command show it.

Editing (`updateScenario(scenario, original)`) writes the fields differing from the original only, and applies them at once for the active one: a quota or the tray may change the others while the dialog is open.

The Groups and the Proxies keep all the Scenarios valid in their own transactions: a new Group's bit is set in each by its `enabled` (else it would be disabled there, blocking its programs), a deleted Group's bit is cleared, a deleted Proxy is reset to none (the traffic goes directly then).

## UI

- `ConfScenarioManagerRpc` in the client; the `scenario` command (`controlcommandscenario.cpp`): `list`, `report`, `switch`, `add`, `set`, `del`. `add` and `set` reject a missing Group (`ControlCommandUtil::groupsExist()`), unlike the `prog` command.
- The Scenarios window (`form/scenario/`, `ScenarioListModel`), the dialog; their help section is `scenarios`. The Default Proxy column adds "(Proxy disabled)" to a proxy's name if the Scenario's Proxy Enabled is off: the proxy isn't used then.
- Hidden while there is one Scenario only: the tray's Scenario menu, the line of `TrayStatusWindow` and `ScenarioInfo` (`form/controls/`), the note on the values changed in the active Scenario only (the Options page's Traffic, the IP Addresses' LAN, the Proxies window's Default Proxy, the Enabled of `GroupEditDialog`). Its visibility is set by its own `updateInfo()` only: hide it by an empty text, as for a new Group, whose state is set in all the Scenarios. The name of the last two: `ScenarioListModel::activeScenarioName()`, empty for one Scenario. A flag added to the Scenarios is to be named in the note of its page.
- The learnt programs' deletion is warned of by `ScenariosController::learntAppsDeletedWarning()` (empty: nothing is deleted): in the tray's question before a switch (asked then without `confirmTrayFlags` too), in the window's one on removing the active Scenario (the default one is switched on), in the window's "Switch to Scenario" and on saving the active Scenario in the dialog, which ask only then. The dialog's one is by the edited flags (its overload): by the id the active Scenario has the current ones. The question of a switch is built by `ScenariosController::switchQuestion()`. The command doesn't warn.

## Effects of a switch

- The open connections are checked again, as after the same edit by hand: the newly blocked ones are cut and don't come back on switching back.
- A change of `filterLocals` re-registers the WFP filters (`driver.md`); of `proxyEnabled` starts or stops the relay.
- Leaving Auto-Learn sets `AutoLearnOff`, so with `progRemoveLearntApps` the learnt programs are removed. The Auto-Learn timer's switch to Ask is remembered in the Scenario.

Known limitations: the DB and the ini aren't written in one transaction (a crash between them leaves the old Scenario active with the new Groups); the Groups and the flags go to the driver by two calls.
