@echo off
if not defined QTDIR set "QTDIR=D:\Qt\6.11.1\mingw_64"
if not defined MINGW_BIN set "MINGW_BIN=%QTDIR%\..\..\Tools\mingw1310_64\bin"
set "PATH=%QTDIR%\bin;%MINGW_BIN%;%QTDIR%\..\..\Tools\Ninja;%PATH%"
