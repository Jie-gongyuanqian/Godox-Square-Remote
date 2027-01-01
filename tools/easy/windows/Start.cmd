@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not exist "runtime\python.exe" (
 echo Extract the entire ZIP before opening Start.cmd.
 pause
 exit /b 1
)
"runtime\python.exe" -B -X utf8 "runtime\panel.py"
if errorlevel 1 pause
popd
