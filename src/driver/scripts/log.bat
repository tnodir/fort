@rem Write the message to the console and to the log file, if any

@echo %*
@if defined LOGFILE >>"%LOGFILE%" echo %*
