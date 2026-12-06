@rem Re-install driver

@cd "%~dp0"
@echo off

%ComSpec% /C "%~dp0uninstall.bat"

if not ERRORLEVEL 1 call "%~dp0install.bat" /SILENT

set RCODE=%ERRORLEVEL%
if %RCODE% neq 0 if not "%1" == "/SILENT" (
    pause
)
exit /b %RCODE%
