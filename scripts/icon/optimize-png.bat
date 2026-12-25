@echo off
rem Losslessly compress PNG files in place: optimize-png.bat <files, masks or folders>
if "%~1"=="" (
  echo Usage: %~nx0 ^<files, masks or folders^>
  exit /b 1
)
oxipng -o max -Z -a --strip all -r %*
