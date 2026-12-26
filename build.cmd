@echo off
rem build.cmd   checks, builds farscreen.exe and gives it its icon
cd /d "%~dp0"
call env.cmd
blood build farscreen.look.main -o farscreen.exe || exit /b 1
powershell -NoProfile -ExecutionPolicy Bypass -File tools\icon.ps1 farscreen.exe art\farscreen.ico || exit /b 1
echo farscreen.exe is ready
