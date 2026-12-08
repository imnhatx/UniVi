@echo off
setlocal
where cl.exe >nul 2>nul
if errorlevel 1 (
  echo Run this script from an x64 Native Tools Command Prompt.
  exit /b 1
)
pushd "%~dp0.."
if not exist build\Release mkdir build\Release
if not exist build\evidence mkdir build\evidence
cl /nologo /utf-8 /EHsc /O2 /MT /W0 /std:c++17 /Fo:build\Release\ /Fe:build\Release\readiness-tests.exe source\readiness-tests.cpp source\FocusReadiness.cpp
if errorlevel 1 goto :failed
cl /nologo /utf-8 /EHsc /O2 /MT /W0 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /std:c++17 /Fo:build\Release\ /Fe:build\Release\uia-tests.exe source\uia-tests.cpp source\UiaSupport.cpp ole32.lib oleaut32.lib uiautomationcore.lib
if errorlevel 1 goto :failed
cl /nologo /utf-8 /EHsc /O2 /MT /W0 /std:c++17 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Fo:build\Release\ /Fe:build\Release\startup-tests.exe source\startup-tests.cpp source\StartupPolicy.cpp advapi32.lib user32.lib shell32.lib
if errorlevel 1 goto :failed
cl /nologo /utf-8 /EHsc /O2 /MT /bigobj /W0 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS /D_SILENCE_ALL_CXX17_DEPRECATION_WARNINGS /std:c++17 /I source /Fo:build\Release\ /Fe:build\Release\vni-tests.exe source\tests.cpp source\Config.cpp source\Engine\Engine.cpp source\Engine\Vietnamese.cpp source\Engine\SmartSwitchKey.cpp source\Engine\Driver.cpp
if errorlevel 1 goto :failed
cl /nologo /utf-8 /EHsc /O2 /MT /bigobj /W0 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS /D_SILENCE_ALL_CXX17_DEPRECATION_WARNINGS /std:c++17 /I source /Fo:build\Release\ /Fe:build\Release\boundary-tests.exe source\BoundaryTests.cpp source\BoundaryKeys.cpp source\Config.cpp source\Engine\Engine.cpp source\Engine\Vietnamese.cpp source\Engine\SmartSwitchKey.cpp source\Engine\Driver.cpp
if errorlevel 1 goto :failed
cl /nologo /utf-8 /EHsc /O2 /MT /W0 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS /std:c++17 /I source /Fo:build\Release\ /Fe:build\Release\remote-policy-tests.exe source\RemoteInputPolicyTests.cpp source\RemoteInputPolicy.cpp advapi32.lib user32.lib
if errorlevel 1 goto :failed
cl /nologo /utf-8 /EHsc /O2 /MT /W0 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS /std:c++17 /I source /Fo:build\Release\ /Fe:build\Release\remote-backend-tests.exe source\RemoteInputBackendTests.cpp source\RemoteInputBackend.cpp source\RemoteInputPolicy.cpp advapi32.lib user32.lib
if errorlevel 1 goto :failed
rem The baseline gate model is an optional audit fixture and is not part of the candidate source.
if exist evidence\baseline-gate-model.cpp (
 cl /nologo /utf-8 /EHsc /O2 /MT /W0 /std:c++17 /Fo:build\evidence\ /Fe:build\evidence\baseline-gate-model.exe evidence\baseline-gate-model.cpp
 if errorlevel 1 goto :failed
)
popd
exit /b 0
:failed
set result=%errorlevel%
popd
exit /b %result%
