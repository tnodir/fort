@rem Setup the log file and write the header: the arguments with the time

@rem The log file's folder is given by FORT_DRIVER_LOG_DIR, else log to the console only
@set "LOGFILE="
@set "TOLOG="
@if not defined FORT_DRIVER_LOG_DIR @goto HEADER

@rem The ".log" suffix keeps it out of the Fort's logs rotation by "log_fort_*.txt"
@set "LOGFILE=%FORT_DRIVER_LOG_DIR%\log_fort_driver.log"

@if exist "%LOGFILE%" @for %%f in ("%LOGFILE%") do @(
    @if %%~zf gtr 262144 @move /Y "%LOGFILE%" "%FORT_DRIVER_LOG_DIR%\log_fort_driver-old.log" >NUL
)

@rem A failed redirection skips its command: don't redirect to an unwritable file
@(>>"%LOGFILE%" echo.) 2>NUL || @set "LOGFILE="

@rem Appended to a command, redirects its output to the log file
@if defined LOGFILE @set TOLOG=^>^>"%LOGFILE%" 2^>^&1

:HEADER
@call "%~dp0log.bat" %*: %DATE% %TIME%
