@echo off
setlocal
call "%~dp0qt-env.cmd"
ctest --test-dir "%~dp0..\build-qt6" --output-on-failure %*
exit /b %errorlevel%
