@rem Make deploy\out\FortFirewall-<version>-windows10-arm64.exe of build\build-win10-arm64 and the driver, and its GnuPG signature
@rem Usage: build-win10-arm64.bat [max], "max": the maximum compression (for a release), else none

@call "%~dp0make-installer.bat" win10-arm64 -windows10-arm64 %1
