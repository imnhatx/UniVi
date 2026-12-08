@echo off
setlocal
if defined MINGW_BIN set "PATH=%MINGW_BIN%;%PATH%"

pushd "%~dp0.."
if not exist build\Release mkdir build\Release

g++ -std=c++17 -O2 -static -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -I source source\readiness-tests.cpp source\FocusReadiness.cpp -o build\Release\readiness-tests.exe
if errorlevel 1 goto :failed

g++ -std=c++17 -O2 -static -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -I source source\uia-tests.cpp source\UiaSupport.cpp -lole32 -loleaut32 -luiautomationcore -luuid -o build\Release\uia-tests.exe
if errorlevel 1 goto :failed

g++ -std=c++17 -O2 -static -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -I source source\startup-tests.cpp source\StartupPolicy.cpp -ladvapi32 -luser32 -lshell32 -o build\Release\startup-tests.exe
if errorlevel 1 goto :failed

g++ -std=c++17 -O2 -static -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -I source source\tests.cpp source\Config.cpp source\Engine\Engine.cpp source\Engine\Vietnamese.cpp source\Engine\SmartSwitchKey.cpp source\Engine\Driver.cpp -o build\Release\vni-tests.exe
if errorlevel 1 goto :failed

g++ -std=c++17 -O2 -static -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -I source source\BoundaryTests.cpp source\BoundaryKeys.cpp source\Config.cpp source\Engine\Engine.cpp source\Engine\Vietnamese.cpp source\Engine\SmartSwitchKey.cpp source\Engine\Driver.cpp -o build\Release\boundary-tests.exe
if errorlevel 1 goto :failed

g++ -std=c++17 -O2 -static -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -I source source\RemoteInputPolicyTests.cpp source\RemoteInputPolicy.cpp -ladvapi32 -luser32 -o build\Release\remote-policy-tests.exe
if errorlevel 1 goto :failed

g++ -std=c++17 -O2 -static -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -I source source\RemoteInputBackendTests.cpp source\RemoteInputBackend.cpp source\RemoteInputPolicy.cpp -ladvapi32 -luser32 -o build\Release\remote-backend-tests.exe
if errorlevel 1 goto :failed

g++ -std=c++17 -O2 -static -municode source\live-test.cpp -luser32 -lgdi32 -o build\Release\vni-live-test.exe
if errorlevel 1 goto :failed

popd
exit /b 0
:failed
set result=%errorlevel%
popd
exit /b %result%
