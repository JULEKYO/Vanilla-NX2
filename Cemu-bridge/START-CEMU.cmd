@echo off
cd /d "%~dp0"
if not exist "cemu-audio-loopback.exe" set VANILLA_AUDIO=0
python -u -B bridge_v19_fresh.py %*
pause
