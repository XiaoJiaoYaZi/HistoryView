@echo off
setlocal
call "%~dp0qt-env.cmd"
cmake -S "%~dp0.." -B "%~dp0..\build-qt6" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=%QTDIR%" %*
if errorlevel 1 exit /b %errorlevel%
cmake --build "%~dp0..\build-qt6" --parallel 4
exit /b %errorlevel%
