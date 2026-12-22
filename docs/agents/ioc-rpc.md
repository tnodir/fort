# IoC container, RPC mirroring and IPC

## IoC container

`IocContainer` (`src/ui/util/ioc/ioccontainer.h`, `IoC<T>()`) is a thread-pinned, type-id-indexed service locator of max `IOC_MAX_SIZE` = 48 types: the ids are given on the first use, so all the types of all the roles count, and its `Q_ASSERT` isn't compiled in the release builds. Services derive from `IocService` (`setUp()`/`tearDown()`). The `setUp()`s run in the order of the registration (`setupServices()`): a service using another's state in its `setUp()` takes it by `Fort::dependency<T>()`, which sets that one up first (cf. `TaskManager::setUp()`, `ZoneListModel`). The typed accessors are in `src/ui/fortglobal.h` (`Fort::confManager()`, …).

## Master and client

`setupServices()` (`src/ui/fortmanager.cpp`) registers a master's real managers or a client's `*Rpc` subclasses (`src/ui/rpc/`), which implement the same interface by marshalling the calls over IPC to the service.

## IPC and the control commands

IPC is `QLocalServer`/`QLocalSocket` (`src/ui/control/`): `ControlManager` listens (world-accessible when running as service), `ControlWorker` frames the requests, `RpcManager` (`src/ui/rpc/`) dispatches them, `control/command/controlcommand*.cpp` implement the CLI commands. A result is waited for 3 × 700 ms at most: a longer call passes its `waitMsecs` to `doOnServer()`, and the command calling it overrides `resultWaitMsecs()` too (cf. the backup's `ControlWorker::backupWaitMsecs`). `ControlManager::connectToAnyServer()` tries the UI process first, so with a service and a running tray a `-c` command runs in the UI **client** (the `*Rpc` managers, a read-only conf DB): a manager method that a `ControlCommand*` calls to change state needs its `…Rpc` override; test the control commands with the tray running too.

`--json`: the client appends it as the last argument, `ControlCommandManager::processCommand()` takes it off into `ProcessCommandResult::isJson`. A command printing an object or a list gives its `QVariantMap` to `ControlCommandUtil::setObjectResult()`/`setListResult()`, which print the text or the JSON, and says so by `supportsJson()`, which checks the action only: missing arguments still get the usage text. The client checks it once, in `ControlCommandManager::processCommandClient()`: the other commands fail with `--json` before anything is sent or run. The errors are printed as plain text with `--json` too: a script checks the exit code before parsing the output.
