@echo off
chcp 65001 >nul
rem One-click release: push branch and tag, create GitHub Release,
rem upload the portable zip and the installer from dist.
rem Usage: release.bat          publish
rem        release.bat -DryRun  check only, no changes
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0release.ps1" %*
echo.
pause
