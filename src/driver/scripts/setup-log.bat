@rem Setup the log file and write the header: the arguments with the time

@rem The log file in the installed service's logs folder, also for the portable version:
@rem the Report Archive collects it
@set "LOGDIR=%ProgramData%\Fort Firewall\logs"

@if not exist "%LOGDIR%" @mkdir "%LOGDIR%" 2>NUL

@rem The ".log" suffix keeps it out of the Fort's logs rotation by "log_fort_*.txt"
@set "LOGFILE=%LOGDIR%\log_fort_driver.log"

@if exist "%LOGFILE%" @for %%f in ("%LOGFILE%") do @(
    @if %%~zf gtr 262144 @move /Y "%LOGFILE%" "%LOGDIR%\log_fort_driver-old.log" >NUL
)

@rem A failed redirection skips its command: don't redirect to an unwritable file
@(>>"%LOGFILE%" echo.) 2>NUL || @set "LOGFILE=NUL"

@call "%~dp0log.bat" %*: %DATE% %TIME%
