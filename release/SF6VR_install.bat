@echo off
setlocal EnableExtensions
title Street Fighter 6 VR - install or uninstall
cd /d "%~dp0"

echo.
echo  Street Fighter 6 VR
echo  ===================
echo.
echo   1  Install (or update)
echo   2  Uninstall (puts the game back exactly as it was)
echo.
set "CHOICE="
set /p CHOICE=" Type 1 or 2 and press Enter: "
if defined CHOICE set "CHOICE=%CHOICE: =%"
if "%CHOICE%"=="1" set "MODE=install"
if "%CHOICE%"=="2" set "MODE=uninstall"
if not defined MODE (
    echo.
    echo  Nothing done.
    goto :done
)

if not exist "%~dp0SF6VR_setup.ps1" (
    echo.
    echo  SF6VR_setup.ps1 is missing. Extract the whole zip again, then run this file from the extracted folder.
    goto :done
)

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0SF6VR_setup.ps1" -Mode %MODE% -Here "%~dp0."

:done
echo.
pause
