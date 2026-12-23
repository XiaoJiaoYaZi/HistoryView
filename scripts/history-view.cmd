@echo off
setlocal
set "exe=%~dp0..\build-qt6\mapnative-history.exe"
if not exist "%exe%" set "exe=%~dp0..\build-qt6\history-install\bin\mapnative-history.exe"
if not exist "%exe%" (
    echo Run scripts\build.cmd first.
    exit /b 1
)
call "%~dp0qt-env.cmd"
if exist "%~dp0..\history-data\converted\manifest.json" if not defined MAPNATIVE_HISTORY_DATA if not defined MAPBOX_HISTORY_DATA set "MAPNATIVE_HISTORY_DATA=%~dp0..\history-data\converted"
"%exe%" %*
exit /b %errorlevel%
