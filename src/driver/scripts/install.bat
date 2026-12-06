@rem Install driver

@call "%~dp0setup-vars.bat"
@call "%~dp0setup-log.bat" Install the driver


@rem Copy driver to system storage
@if exist "%DSTPATH%" (
    @call "%~dp0log.bat" Error: Driver already installed. Uninstall it first: "%DSTPATH%"
    @set RCODE=1
    @goto EXIT
)


@if not exist "%SystemRoot%\System32\robocopy.exe" @goto USE_COPY

robocopy "%SRCDIR%" "%DSTDIR%" "%FILENAME%" /R:0 /NJH /NJS /NDL /NP >>"%LOGFILE%" 2>&1
@if ERRORLEVEL 2 (
    @call "%~dp0log.bat" Error: Cannot copy driver to system: "%SRCDIR%" "%DSTDIR%" "%FILENAME%"
    @set RCODE=%ERRORLEVEL%
    @goto EXIT
)

@goto END_USE_COPY

:USE_COPY

copy "%SRCPATH%" "%DSTPATH%" >>"%LOGFILE%" 2>&1
@if ERRORLEVEL 1 (
    @call "%~dp0log.bat" Error: Cannot copy driver to system: "%SRCPATH%" "%DSTPATH%"
    @set RCODE=%ERRORLEVEL%
    @goto EXIT
)

:END_USE_COPY


@rem Create the driver service: Fort Firewall starts it, when HVCI isn't running
sc create %DRIVERSVC% binPath= "%DSTPATH%" type= kernel start= demand ^
	group= "NetworkProvider" depend= BFE DisplayName= "%DISPNAME%" >>"%LOGFILE%" 2>&1
@if ERRORLEVEL 1 (
    @call "%~dp0log.bat" Error: Cannot create a service: %DRIVERSVC% "%DSTPATH%"
    @set RCODE=%ERRORLEVEL%
    @goto EXIT
)

@rem Start the FortFirewall service
@sc start %FORTSVC% >>"%LOGFILE%" 2>&1


@set RCODE=0
@goto EXIT

:EXIT
@call "%~dp0log.bat" End execution... Result Code = %RCODE%
@if %RCODE% neq 0 if not "%1" == "/SILENT" (
    @pause
)
@exit /b %RCODE%
