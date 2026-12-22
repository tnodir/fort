@rem Make deploy\out\FortFirewall-<version>-windows-x86.exe of build\build-win7 and the drivers, and its GnuPG signature
@rem Usage: build-win7.bat [max], "max": the maximum compression (for a release), else none

@call "%~dp0make-installer.bat" win7 -windows-x86 %1
