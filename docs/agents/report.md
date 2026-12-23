# Report archive

`ReportManager` (`src/ui/report/`) creates a ZIP of the diagnostic files for a bug report.

## Builder

`ReportBuilder` (on `util/zipwriter`) adds: the ServiceLogs or UserLogs (`log_fort_*.txt`, `crash_fort_*`) with the driver scripts' `log_fort_driver*.log` (only when `FORT_DRIVER_LOG_DIR` is set: `installer.md`) and the installer's `SetupLog.txt` (`AutoUpdateManager::installerArgs()`), the driver's System log events (`wevtutil` → `fortfw-events.xml`, recoded from the ANSI code page), the Service Control Manager's events of the driver's and Fort's services (`scm-events.xml`, by their names and display names), `netsh wfp show state` (`wfpstate.xml`, by a temporary file), `system.txt` (the version, `ver`, `sc query`/`sc qc` of the driver and the service), the folders' `icacls` (`permissions.txt`) and `errors.txt`. A failed step is recorded in the errors and skipped: only a failed archive fails the report. Each command is killed after a minute; `ReportCancel` kills the running one from another thread; a cancelled or failed archive is removed by `close()`.

## Master and clients

The master's `ReportManager` builds the report in a thread into `<profile>/report/FortReport-<id>.zip`, one at a time (`createReport()` returns the id, `ReportBusy` or `ReportFailed`), and signals `reportCreated(id, ok)`, to the clients too (`ReportManagerRpc`).

- The `report` folder keeps the profile's inherited permissions: the users read the service's reports. The archive isn't sent over the IPC: its messages are limited to 1 MB. `ZipWriter::create()` fails on an existing file, so the service doesn't write into a file planted under a report's name; `netsh`'s file is a `QTemporaryFile` in the process's temp folder.
- The client copies the report to the user's path and appends its own UserLogs and folders' permissions with the `-user` suffix (`ReportManager::copyReport()`, in a thread for the UI), by a randomly named temporary file in the path's folder renamed over the path when done: an existing file stays on a failure. The paths are taken in the main thread (`ClientReport`): the IoC container is per thread. Then the client asks the master to remove the report (`Rpc_ReportManager_removeReport`, not validated unlike `createReport`: the control client sends it by a new connection, which the entered password doesn't validate; so any local process may remove a report before it's copied); the master ignores a client's `reportCreated`. The master removes the reports older than 10 minutes before a new build, and all of them at its start.
- The service's stop cancels the build; a client resets its pending save on the service's disconnect.

Help > "Create Report Archive": the UI's saving state is in `ReportManager` (`saveReport()`, `isSaving()`, `savingChanged()`), not in the Main window: `ReportController` only asks for the path; `MainMenuBar` disables the action while saving and while the password is required.

## Control command

`ControlCommandReport` (`report <file-path>`): the service creates the report (by the action password) and answers when it's done with the report's id as the result's text; the control process copies it itself, so the service doesn't write to the user's path. Without the running service (stopped or none) the control process creates the report in the user's path itself by `ReportManager::createLocalReport()`, with the service's profile logs as the ServiceLogs, by its own rights, past the password and the disabled command line.
