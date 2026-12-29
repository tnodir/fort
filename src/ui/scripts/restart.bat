@rem Restart the UI process after Installer

@rem Timeout seconds
@set seconds=300

:LOOP

@rem Delay for 1 second: "timeout" needs a console's input
@ping -n 2 -w 1000 127.0.0.1 >NUL

@if not exist inst.tmp @goto END

@set /a seconds=%seconds%-1
@if "%seconds%" == "0" @goto END

@goto LOOP


:END
start FortFirewall.exe --launch
