@echo off
setlocal
where cl.exe >nul 2>nul
if errorlevel 1 (
  echo Run this script from an x64 Native Tools Command Prompt.
  exit /b 1
)
pushd "%~dp0.."
if not exist build\Release mkdir build\Release
rc /nologo /I source /fo build\Release\UniVNI.res source\UniVNI.rc
if errorlevel 1 goto :failed
cl /nologo /utf-8 /EHsc /O2 /MT /bigobj /W0 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /D_SILENCE_ALL_CXX17_DEPRECATION_WARNINGS /std:c++17 /Fo:build\Release\ /Fe:build\Release\UniVNI.exe source\main.cpp source\BoundaryKeys.cpp source\RemoteInputPolicy.cpp source\RemoteInputBackend.cpp source\StartupPolicy.cpp source\FocusReadiness.cpp source\UiaSupport.cpp source\Config.cpp source\Engine\Engine.cpp source\Engine\Vietnamese.cpp source\Engine\SmartSwitchKey.cpp source\Engine\Driver.cpp build\Release\UniVNI.res user32.lib gdi32.lib shell32.lib advapi32.lib ole32.lib oleaut32.lib uiautomationcore.lib /link /SUBSYSTEM:WINDOWS
if errorlevel 1 goto :failed
popd
exit /b 0
:failed
set result=%errorlevel%
popd
exit /b %result%
