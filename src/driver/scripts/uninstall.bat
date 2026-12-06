@rem Uninstall driver

@call "%~dp0setup-vars.bat"
@call "%~dp0setup-log.bat" Uninstall the driver


@rem Stop the FortFirewall service: the driver can't unload while the service has it open
@call :STOP_SERVICE %FORTSVC%


@rem Stop the driver service
@call :STOP_SERVICE %DRIVERSVC%
@set "DRIVER_STOP_RCODE=%ERRORLEVEL%"


@rem Remove the driver service: it's only marked for deletion till the driver unloads
@sc delete %DRIVERSVC% >>"%LOGFILE%" 2>&1
@set "RCODE=%ERRORLEVEL%"

@rem 1060: ERROR_SERVICE_DOES_NOT_EXIST, 1072: ERROR_SERVICE_MARKED_FOR_DELETE
@if %RCODE% neq 0 if %RCODE% neq 1060 if %RCODE% neq 1072 (
    @call "%~dp0log.bat" Error: Cannot delete a service: %DRIVERSVC%
    @goto EXIT
)

@rem The loaded driver keeps its service marked for deletion: don't wait for it
@if %DRIVER_STOP_RCODE% neq 0 @goto MARKED_FOR_DELETE

@call :WAIT_STATE %DRIVERSVC% NONE
@if ERRORLEVEL 1 @goto MARKED_FOR_DELETE


@rem Remove driver from system storage
@if exist "%DSTPATH%" (
    Del "%DSTPATH%" >>"%LOGFILE%" 2>&1
)

@if exist "%DSTPATH%" (
    @call "%~dp0log.bat" Error: Cannot delete the driver: "%DSTPATH%"
    @set RCODE=1
    @goto EXIT
)


@set RCODE=0
@goto EXIT


:MARKED_FOR_DELETE
@call "%~dp0log.bat" Error: The service is marked for deletion: %DRIVERSVC% [%SVC_STATE%]. Restart Windows to delete it.
@set RCODE=1072
@goto EXIT


@rem Stop the service and wait for it to stop: set ERRORLEVEL to 1 if it's not stopped
:STOP_SERVICE
@call :GET_STATE %1
@if "%SVC_STATE%" == "NONE" @exit /b 0
@if "%SVC_STATE%" == "STOPPED" @exit /b 0

@sc stop %1 >>"%LOGFILE%" 2>&1

@rem 1061: ERROR_SERVICE_CANNOT_ACCEPT_CTRL, e.g. it's already stopping
@if %ERRORLEVEL% neq 0 if %ERRORLEVEL% neq 1061 @goto STOP_SERVICE_ERROR

@call :WAIT_STATE %1 STOPPED
@if not ERRORLEVEL 1 @exit /b 0

:STOP_SERVICE_ERROR
@call "%~dp0log.bat" Warning: The service is not stopped: %1 [%SVC_STATE%]
@exit /b 1


@rem Wait for the service's state or its deletion: set ERRORLEVEL to 1 on timeout
:WAIT_STATE
@set "WAIT_COUNT=%WAIT_SECONDS%"

:WAIT_STATE_LOOP
@call :GET_STATE %1
@if "%SVC_STATE%" == "NONE" @exit /b 0
@if "%SVC_STATE%" == "%2" @exit /b 0

@set /a WAIT_COUNT-=1
@if %WAIT_COUNT% leq 0 @exit /b 1

@rem Wait for a second
@ping -n 2 -w 1000 127.0.0.1 >NUL
@goto WAIT_STATE_LOOP


@rem Set SVC_STATE to the service's state, e.g. RUNNING, STOP_PENDING, STOPPED, or NONE if absent
:GET_STATE
@set "SVC_STATE="

@sc query %1 >NUL 2>&1
@if %ERRORLEVEL% equ 1060 (
    @set "SVC_STATE=NONE"
    @exit /b 0
)

@rem The labels are localized: find the state's line by its value, e.g. ": 4  RUNNING"
@for /f "tokens=2 delims=:" %%a in ('sc query %1 ^| findstr /R /C:": [1-7]  STOPPED" /C:": [1-7]  RUNNING" /C:": [1-7]  PAUSED" /C:": [1-7]  [A-Z]*_PENDING"') do (
    @for /f "tokens=2" %%s in ("%%a") do @set "SVC_STATE=%%s"
)
@exit /b 0


:EXIT
@call "%~dp0log.bat" End execution... Result Code = %RCODE%
@exit /b %RCODE%
