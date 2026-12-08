@echo off
setlocal
where cl.exe >nul 2>nul
if errorlevel 1 (
  echo Run this script from an x64 Native Tools Command Prompt.
  exit /b 1
)
set "baseline=%~f1"
if not defined baseline set "baseline=%~dp0..\..\evidence\baseline-FocusReadiness.cpp"
if not exist "%baseline%" (
  echo Usage: build-baseline-repro.cmd path-to-baseline-FocusReadiness.cpp
  exit /b 1
)
pushd "%~dp0.."
if not exist build\baseline-repro mkdir build\baseline-repro
cl /nologo /utf-8 /EHsc /O2 /MT /W0 /std:c++17 /I source /Fo:build\baseline-repro\ /Fe:build\baseline-repro\baseline-readiness-repro.exe "%baseline%" source\readiness-tests.cpp
if errorlevel 1 goto :failed
popd
exit /b 0
:failed
set result=%errorlevel%
popd
exit /b %result%
