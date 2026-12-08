@echo off
setlocal
pushd "%~dp0.."
build\Release\readiness-tests.exe
if errorlevel 1 goto :failed
build\Release\uia-tests.exe
if errorlevel 1 goto :failed
build\Release\startup-tests.exe source\UniVNI.iss
if errorlevel 1 goto :failed
build\Release\vni-tests.exe
if errorlevel 1 goto :failed
build\Release\boundary-tests.exe
if errorlevel 1 goto :failed
build\Release\remote-policy-tests.exe
if errorlevel 1 goto :failed
build\Release\remote-backend-tests.exe
if errorlevel 1 goto :failed
popd
exit /b 0
:failed
set result=%errorlevel%
popd
exit /b %result%
