@echo off
setlocal
if defined MINGW_BIN set "PATH=%MINGW_BIN%;%PATH%"

pushd "%~dp0.."
if not exist build\Release mkdir build\Release

windres -I source source\UniVNI.rc -O coff -o build\Release\UniVNI.res.o
if errorlevel 1 goto :failed

g++ -std=c++17 -O2 -static -mwindows -municode -DNOMINMAX -DWIN32_LEAN_AND_MEAN -DUNICODE -D_UNICODE -D_CRT_SECURE_NO_WARNINGS -I source source\main.cpp source\BoundaryKeys.cpp source\RemoteInputPolicy.cpp source\RemoteInputBackend.cpp source\StartupPolicy.cpp source\FocusReadiness.cpp source\UiaSupport.cpp source\Config.cpp source\Engine\Engine.cpp source\Engine\Vietnamese.cpp source\Engine\SmartSwitchKey.cpp source\Engine\Driver.cpp build\Release\UniVNI.res.o -luser32 -lgdi32 -lshell32 -ladvapi32 -lole32 -loleaut32 -luiautomationcore -luuid -o build\Release\UniVNI.exe
if errorlevel 1 goto :failed

popd
exit /b 0
:failed
set result=%errorlevel%
popd
exit /b %result%
