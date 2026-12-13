@echo off
setlocal
cd /d "%~dp0.."
echo FIRST INSTALL: replaces firmware and clears game/Wi-Fi/binding settings.
echo Only for Waveshare ESP32-S3-Touch-LCD-1.54, 16MB Flash / 8MB PSRAM.
set /p "CFP_PORT=Enter port (for example COM9), or Enter to cancel: "
if not defined CFP_PORT exit /b 1
python release\flash.py --mode install --port "%CFP_PORT%"
set "CFP_RESULT=%ERRORLEVEL%"
pause
exit /b %CFP_RESULT%
