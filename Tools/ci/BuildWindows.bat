@echo off
REM Pax Aeterna Remake - Windows-Build (UBT)
powershell -ExecutionPolicy Bypass -File "F:\PaxAeterna\Tools\ci\build_windows.ps1"
exit /b %ERRORLEVEL%
