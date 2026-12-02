# Build, tests, translations and deployment

The rules that matter when editing the code (the static Qt's limits, `NDEBUG`, the `.pro` files, `FORT_WIN7_COMPAT`, the driver's amalgamation) are in `AGENTS.md`; this file has how to build and run.

## UI

Everything is qmake + MSVC; builds are out-of-source, one directory per target. Run from a Visual Studio command prompt.

```bat
:: Configure once per build dir
cd build\build-win10
<qt-static>\bin\qmake.exe -o Makefile ..\..\src\FortFirewall.pro -spec win32-msvc ^
    "CONFIG-=qml_debug" "CONFIG+=driver_payload" "CONFIG+=tests"
:: Build
jom      :: or nmake
```

- Qt is a custom static build: `<qt-static>` is the `-prefix` of `deploy/qt-build.bat` (win10 x64), `deploy/qt-build-win7.bat`, `deploy/qt-build-arm64.bat`, where the disabled features are listed.
- A debug build (asserts on) uses a regular Qt install (`QT_HOME`, which has the debug libs) in a separate build dir: `%QT_HOME%\bin\qmake.exe -o Makefile ..\..\src\FortFirewall.pro -spec win32-msvc "CONFIG+=debug" "CONFIG-=release" "CONFIG+=tests"` + `jom`; run its binaries with `%QT_HOME%\bin` in `PATH`.
- `CONFIG+=tests` adds the `driver` (user-mode driver test app) and `tests` subprojects; `CONFIG+=driver_payload` adds `driver_payload`. Without them only `ui` + `ui_bin` are built.
- `scripts\make\` builds all the targets from a plain console, setting up the compilers' environments themselves: `ui\make-all.bat` (`build\build-win7`, `build\build-win10`, `build\build-win10-arm64`; one by `ui\build-<target>.bat [make args]`), `driver\make-all.bat` (the drivers by the EWDKs), `driver-loader\make-all.bat` (the loaders of the built drivers), `deploy\make-all.bat` (the installers in `deploy\out` and their GnuPG signatures `*.exe.sig`; one by `deploy\build-<target>.bat`); they stop at the first error. The machine's paths (EWDKs, VS `vcvars*.bat`, static Qts, jom, the payloads' key, Inno Setup, `gpg.exe`, the signing key and its passphrase's file) are set in `config.bat`.
- The `win7` UI build is configured with `"CONFIG+=win7"` (`scripts\make\ui\build-win7.bat`), which defines `FORT_WIN7_COMPAT` (`src/global.pri`), as the driver's `win7` config does.
- `dns/` builds the static lib `FortFirewallDnsLib` (the DNS forwarder's messages, listener and resolvers: the c-ares one and the DNS over HTTPS one, with c-ares in `dns/3rdparty/`; its files included as `<dns/dnsquery.h>`), which `ui` includes and links (`FortFirewallUI.pri`).

## Kernel driver

Built with MSBuild + WDK, not qmake:

```bat
src\driver\msvcbuild-win10-64.bat        :: -> build\build-driver-win10\x64\fortfw.sys
src\driver\msvcbuild-win7-32.bat         :: msvcbuild.bat <PLAT> <CONFIG> <ARCH>
src\driver\loader\msvcbuild-win10-64.bat :: driver loader (fortfwdl.sys payload wrapper)
```

With an EWDK instead of an installed WDK, set up the environment non-interactively (`LaunchBuildEnv.cmd` opens a `cmd /k`): `cmd /c "<EWDK>\BuildEnv\SetupBuildEnv.cmd amd64 && src\driver\msvcbuild-win10-64.bat"`. The `win7` targets need an older EWDK (WDK 10.0.20348 builds them; the 26100 one is for `win10`/arm64).

`src/driver/FortFirewallDriver.pro` builds the driver code as a **user-mode** console app (`driver/test/main.c`, which `#include`s the tests' `driver/test/tst_*.c`, plus the `wdm/um_*.c` shims that emulate the kernel APIs): that is how driver logic is exercised without loading a real driver.

## Tests

GoogleTest/GoogleMock; requires the `GOOGLETEST_DIR` env var pointing at a googletest checkout, otherwise the test subprojects are skipped silently. The suites are in `src/tests/`.

```bat
build\build-win10\tests\UtilTest\UtilTest.exe
build\build-win10\tests\UtilTest\UtilTest.exe --gtest_filter=ConfUtilTest.*   :: single test/suite
```

## Translations & deployment

```bat
set QT_HOME=<Qt>\<version>\msvc2022_64    :: a regular Qt install with lupdate/lrelease
scripts\i18n\update_ts.bat         :: lupdate all src/ui/i18n/*.ts
scripts\i18n\release_ts.bat        :: lrelease -> *.qm (merges i18n/qt/qtbase_*.ts)

deploy\setup-deployment-win10.bat  :: stage files per deploy/deployment.json into deploy/build
deploy\create-installer.bat        :: Inno Setup 7 (deploy/FortFirewall.iss)
scripts\make\driver-loader\make-all.bat      :: clear certs, wrap build\build-driver-*\*\fortfw.sys into the loaders
scripts\make\deploy\make-all.bat             :: stage + installer + gpg *.exe.sig for win7, win10, win10-arm64
```
