@echo off
setlocal
cd /d "%~dp0.."
echo UPDATE: factory application only; keeps saved game and settings.
echo Requires the same partition table and factory boot selection.
set /p "CFP_PORT=Enter port (for example COM9), or Enter to cancel: "
if not defined CFP_PORT exit /b 1
python release\flash.py --mode update --port "%CFP_PORT%"
set "CFP_RESULT=%ERRORLEVEL%"
pause
exit /b %CFP_RESULT%
