@echo off
setlocal
cd /d "%~dp0"
echo Close Cemu first.
set "CFG=%APPDATA%\Cemu"
echo If you use portable Cemu, enter its portable folder.
echo Default: %CFG%
set /p "CFG=Config directory [Enter for default]: "
if not exist "%CFG%" (
 echo Directory not found. Please enter the correct Cemu configuration directory.
 pause
 exit /b 1
)
if not exist "%CFG%\controllerProfiles" mkdir "%CFG%\controllerProfiles"
if exist "%CFG%\controllerProfiles\Vanilla-Switch2.xml" (
 echo Vanilla-Switch2.xml already exists. Not overwriting it.
) else (
 copy "%~dp0Vanilla-Switch2.xml" "%CFG%\controllerProfiles\Vanilla-Switch2.xml"
)
echo In Cemu: Options - Input settings - Controller 1 - Profile Vanilla-Switch2 - Load.
pause
