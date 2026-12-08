@echo off
setlocal
call "%~dp0build-release-mingw.cmd"
if errorlevel 1 exit /b %errorlevel%
call "%~dp0build-tests-mingw.cmd"
if errorlevel 1 exit /b %errorlevel%
exit /b 0
