@echo off
rem build.cmd   checks, builds bloodsekai.exe and gives it its icon
cd /d "%~dp0"
call env.cmd
blood build bloodsekai.look.main -o bloodsekai.exe || exit /b 1
powershell -NoProfile -ExecutionPolicy Bypass -File tools\icon.ps1 bloodsekai.exe art\bloodsekai.ico || exit /b 1
echo bloodsekai.exe is ready
