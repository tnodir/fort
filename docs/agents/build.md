# Build, tests, translations and deployment

The rules for editing the code (the static Qt's limits, `NDEBUG`, the `.pro` files, `FORT_WIN7_COMPAT`, the driver's amalgamation) are in `AGENTS.md`.

## UI

From a Visual Studio command prompt, one build dir per target:

```bat
cd build\build-win10
<qt-static>\bin\qmake.exe -o Makefile ..\..\src\FortFirewall.pro -spec win32-msvc ^
    "CONFIG-=qml_debug" "CONFIG+=driver_payload" "CONFIG+=tests"
jom      :: or nmake
```

- `<qt-static>` is the `-prefix` of `deploy/qt-build.bat` (win10 x64), `qt-build-win7.bat`, `qt-build-arm64.bat`, which list the disabled features.
- `CONFIG+=tests` adds the `driver` (user-mode driver test app) and `tests` subprojects, `CONFIG+=driver_payload` the `driver_payload` one; without them only `ui` + `ui_bin` are built. `CONFIG+=win7` defines `FORT_WIN7_COMPAT` (`src/global.pri`).
- A debug build (asserts on) uses a regular Qt install (`QT_HOME`, with the debug libs) in a separate build dir: `%QT_HOME%\bin\qmake.exe -o Makefile ..\..\src\FortFirewall.pro -spec win32-msvc "CONFIG+=debug" "CONFIG-=release" "CONFIG+=tests"` + `jom`; run its binaries with `%QT_HOME%\bin` in `PATH`.
- `scripts\make\` builds from a plain console, setting up the compilers' environments itself, and stops at the first error: `ui\make-all.bat` (`build\build-win7`, `build-win10`, `build-win10-arm64`; one by `ui\build-<target>.bat [make args]`), `driver\make-all.bat` (by the EWDKs), `driver-loader\make-all.bat`, `deploy\make-all.bat` (the installers in `deploy\out` with their GnuPG signatures `*.exe.sig`; one by `deploy\build-<target>.bat`; not compressed without the `max` argument: a release needs it, `deploy\make-all-release.bat` passes it). The machine's paths (EWDKs, `vcvars*.bat`, static Qts, jom, Inno Setup, GnuPG, the payloads' and signing keys) are in `config.bat`.
- `dns/` builds the static lib `FortFirewallDnsLib` (the DNS forwarder's messages, listener, the c-ares and DNS over HTTPS resolvers; c-ares in `dns/3rdparty/`; included as `<dns/dnsquery.h>`), which `ui` links (`FortFirewallUI.pri`).

## Kernel driver

MSBuild + WDK, not qmake:

```bat
src\driver\msvcbuild-win10-64.bat        :: -> build\build-driver-win10\x64\fortfw.sys
src\driver\msvcbuild-win7-32.bat         :: msvcbuild.bat <PLAT> <CONFIG> <ARCH>
src\driver\loader\msvcbuild-win10-64.bat :: driver loader (fortfwdl.sys payload wrapper)
```

With an EWDK, set up its environment non-interactively (`LaunchBuildEnv.cmd` opens a `cmd /k`): `cmd /c "<EWDK>\BuildEnv\SetupBuildEnv.cmd amd64 && src\driver\msvcbuild-win10-64.bat"`. The `win7` targets need an older EWDK (WDK 10.0.20348; the 26100 one is for `win10`/arm64).

`src/driver/FortFirewallDriver.pro` builds the driver code as a user-mode console app (`driver/test/main.c` `#include`s the tests `driver/test/tst_*.c`; the `wdm/um_*.c` shims emulate the kernel APIs).

## Tests

GoogleTest/GoogleMock (`GOOGLETEST_DIR`, else the test subprojects are skipped silently), the suites in `src/tests/`. Each `tst_*.h` is included from the suite's `tst_main.cpp` and must also be listed in the suite's `.pro`. Run a test executable with its build folder as the current directory (`UtilTest` writes `zones/` there). A manager set to the test's `IocContainer` is set up by its first `Fort::dependency<T>()`: don't call its `setUp()` too, and override the `ControlManager`'s one, else the test listens on the installed Fort's pipe (cf. `tst_virustotalmanagerrpc.h`).

- Never wait by the wall clock (`Sleep()`, `QThread::sleep()`, `Start-Sleep` in the VM scripts) for a result: wait for a state or an event the code under test must produce, or for the answer to a later command proving the earlier one was processed. An absence ("no error is reported") is checked after an event guaranteed to come after the moment in question; where there is none, skip the check and say why.
- Don't raise a shared timeout to make one flaky test pass: fix the test.
- A test listening on all the addresses, not on the loopback one only, is a `DISABLED_` one (`NetUtilTest.DISABLED_tcpTableConnsAny`, beside `tcpTableConns` on the loopback ones): the Windows Firewall asks to allow each new path of the program, so each new build tree. Run it on a test machine by `--gtest_also_run_disabled_tests --gtest_filter=<test>`, with a temporary inbound rule for the program.
- An assertion that can't fail is worse than none: before claiming a test covers a fix, disable the fix and see the test fail.

```bat
cd build\build-win10\tests\UtilTest
UtilTest.exe
UtilTest.exe --gtest_filter=ConfUtilTest.*   :: single test/suite
```

## Translations & deployment

```bat
set QT_HOME=<Qt>\<version>\msvc2022_64    :: a regular Qt install with lupdate/lrelease
scripts\i18n\update_ts.bat         :: lupdate all src/ui/i18n/*.ts
scripts\i18n\release_ts.bat        :: lrelease -> *.qm (merges i18n/qt/qtbase_*.ts)

deploy\setup-deployment-win10.bat  :: stage files per deploy/deployment.json into deploy/build
deploy\create-installer.bat [max]  :: Inno Setup 7 (deploy/FortFirewall.iss)
scripts\make\driver-loader\make-all.bat      :: clear certs, wrap build\build-driver-*\*\fortfw.sys into the loaders
scripts\make\deploy\make-all.bat max         :: stage + installer + gpg *.exe.sig for win7, win10, win10-arm64
```
