# CodeScene's checks

## The thresholds and their fixes

As CodeScene measures them (lines of code: non-empty, non-comment, a function's signature included):

- "Complex Method": cyclomatic complexity 9+. Every `case`/`default` label, `if`, loop, `continue`, `&&`, `||` and `?:` adds one (`break` doesn't); split long `switch`es into helpers or a function table indexed by the enum (cf. `fort_conf_rule_filter_check_funcList` in `driver/common/fortconf.c`).
- "Excess Number of Function Arguments": 5+; group them into a struct (cf. `FORT_CALLOUT_ARG`). The WFP callouts' fixed signatures are exempt.
- "Complex Conditional": 2+ `&&`/`||` in one `if`/`while` condition; move the rest into a named helper or early returns.
- "Bumpy Road": 2+ bumps, a bump being a body (an `if`/`else` branch, a loop's or `switch`'s body; not the function's) directly containing a leaf conditional: an `if`/`switch` without nested ones (an `else if` is the chain's next branch). So a loop's guard `if (…) continue;` is a bump beside a branch of the loop's `if` having another `if` (`IpRange::parseList()` @e236f44b1~1); move the nested ones into helpers.
- "Deep, Nested Complexity": 4+ nested `if`/loop/`switch` statements (an `else if` chain is one level); flatten by early `return`/`continue` or move the inner ones into a helper.
- "Large Method": 70+ lines of code. "Lines of Code in a Single File": 1000+; move a part into a file of its own.
- "Duplicated Function Blocks" / "High Degree of Code Duplication": a pair of a file's functions of 10+ lines of code of the same structure (~96%+ of the tokens match with the names and numbers generalized, 40%+ of the identifiers shared): e.g. a handler per IOCTL checking the input's size and calling its setter, a function per group of filters filling them field by field, a reader per log entry type, the two `switch*ConnsWindow()` of `ProgramEditDialog`. Lists of different calls (e.g. `FwpmFilterDeleteByKey0()` of different GUIDs) share too few identifiers to count. Keep the per-item data in a table processed by one function (cf. `fortDeviceControlProcess_list`'s `in_len` in `driver/fortdev.c`, `FORT_PROV_GROUP_ARGS` in `driver/common/fortprov.c`, `g_calloutArgs` in `driver/fortcout.c`; a `static const` table refers to the GUIDs by `const GUID *`), or move the common steps into helpers until each function is under 10 lines (cf. `LogBuffer::appendEntry()`/`takeEntry()`, `DriverCommon::logAppHeaderRead()` returning a struct instead of out-parameters).

## The check

`codescene/cc-check.py` of `dev-tools` (`https://github.com/tnodir/dev-tools`; its `codescene/README.md` has the usage, the options and the thresholds' sources):

```bat
pip install lizard
python <dev-tools>/codescene/cc-check.py --changed --if-braces   :: the files changed vs HEAD
python <dev-tools>/codescene/cc-check.py src/driver/fortdev.c    :: given files
```

- Run it from the repository's root.
- Add a CodeScene directive disabling an issue (`// @CodeScene(disable:"…")` right above the function) only where the code can't follow the rule (e.g. the WFP callouts' fixed signatures) and the user agreed.
- It checks whole files, so a changed file's old issues and duplicated pairs are listed too: fix only the change's new ones (the old ones in a commit of their own, when asked).
- `--if-braces` also runs `check-if-braces.py HEAD` (AGENTS.md's braces rule on the changed lines; without arguments it checks the branch's added lines). A new `if` among a function's existing braceless ones follows them (e.g. `dataDisplayAction()` in `applistmodeldata.cpp`): its report is expected.
- The scripts check only these rules: still read the new lines against the other Conventions.

As of 2026-11-02 no function or file of `src/ui`/`src/driver` hits the thresholds (the largest: `trayicon.cpp` 920 lines of code, `IfacePage::onRetranslateUi()` 65; the user-mode shims' `wdm/um_fwpsk.h` of 1707 lines of declarations aside). The duplicates' criteria were fitted on CodeScene's reports for `fortdev.c` @5ee96826e, `fortprov.c` @c85ba5943, `fortcout.c` @5ee96826e, `logbuffer.cpp` @b43f0a485 and `programeditdialog.cpp` @e35818145 (the lines' similarity, unlike the tokens', missed `readEntryProcKill`/`readEntryFlowClosed`). The script's thresholds are stricter than CodeScene's: its report for `logbuffer.cpp` @f0ba0822d had `writeEntryApp`/`writeEntryProcStart` (tokens 0.95, identifiers 0.45) and `readEntryStatTraf`/`readEntryFlowTraf` (0.94, 0.39), which the script misses; lowered to 0.94/0.35 it would also list 11 pairs of other files not checked against CodeScene's reports. So keep a near-duplicate pair's functions under 10 lines of code even if the script passes them.
