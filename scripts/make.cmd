@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build_ota.ps1" %*
exit /b %ERRORLEVEL%
