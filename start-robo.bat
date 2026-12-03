@echo off
rem starts robo's server. put a shortcut to this in your startup folder (Win+R, type shell:startup)
title Robo
cd /d "%~dp0"
python robo-server.py
pause
