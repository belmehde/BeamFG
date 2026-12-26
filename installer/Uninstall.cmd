@echo off
setlocal DisableDelayedExpansion
chcp 65001 >nul
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0FrameGenNG.ps1" -Action Uninstall -GameRoot "%~dp0.."
set "rc=%errorlevel%"
if not "%rc%"=="0" echo Operation failed. See the message above.
pause
exit /b %rc%
