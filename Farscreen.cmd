@echo off
rem Double-click: the Mac on this PC. Words after it go to the program, for example: Farscreen.cmd window
start "Farscreen" /min "%~dp0farscreen.exe" my-mac.local %*
