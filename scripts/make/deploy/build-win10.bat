@rem Make deploy\out\FortFirewall-<version>-windows10-x86_64.exe of build\build-win10 and the drivers, and its GnuPG signature
@rem Usage: build-win10.bat [max], "max": the maximum compression (for a release), else none

@call "%~dp0make-installer.bat" win10 -windows10-x86_64 %1
