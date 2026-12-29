@echo off
title Technos Acxel-1 iPad Bridge
cd /d "%~dp0"
echo Starting the iPad bridge...
echo If Windows asks about the firewall, click Allow access.
echo.
py -3 bridge.py
if errorlevel 1 python bridge.py
echo.
echo Bridge stopped.
pause
