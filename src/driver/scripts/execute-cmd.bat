@rem Execute the command

@cd "%~dp0"
@echo off

set "SystemPath=%SystemRoot%\System32"
if defined PROGRAMFILES(X86) (
    if exist %SystemRoot%\Sysnative\* set "SystemPath=%SystemRoot%\Sysnative"
)

@rem Run in the caller's console, hidden for the app: /SILENT doesn't pause on an error
%SystemPath%\cmd.exe /C ""%~dp0%1" /SILENT"
