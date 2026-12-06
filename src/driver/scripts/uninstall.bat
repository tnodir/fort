@rem Uninstall driver

@call "%~dp0setup-vars.bat"
@call "%~dp0setup-log.bat" Uninstall the driver


@rem Stop the FortFirewall service
@sc stop %FORTSVC% >>"%LOGFILE%" 2>&1


@rem Stop the driver service
sc stop %DRIVERSVC% >>"%LOGFILE%" 2>&1

@rem Remove the driver service
sc delete %DRIVERSVC% >>"%LOGFILE%" 2>&1
@if ERRORLEVEL 1 (
    @call "%~dp0log.bat" Error: Cannot delete a service: %DRIVERSVC%
    @set RCODE=%ERRORLEVEL%
    @rem @goto EXIT
)


@rem Remove driver from system storage
@if exist "%DSTPATH%" (
    Del "%DSTPATH%" >>"%LOGFILE%" 2>&1
)


@set RCODE=0
@goto EXIT

:EXIT
@call "%~dp0log.bat" End execution... Result Code = %RCODE%
@exit /b %RCODE%
