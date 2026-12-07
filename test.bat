@echo off
setlocal
set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" (echo Visual Studio C++ build tools not found. & exit /b 1)
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1
if not exist build mkdir build
cl /nologo /c /O2 /W4 /EHsc /std:c++17 /utf-8 upload.cpp /Fo"build\upload-test.obj"
if errorlevel 1 exit /b 1
for %%T in (race_recorder capture_session game_time game_name nitro_block stock_parts tlb1 race_lifecycle startup_wait upload_ack) do (
    cl /nologo /O2 /W4 /EHsc /std:c++17 /utf-8 /UNDEBUG /Fo"build\\" test_%%T.cpp /Fe:build\test_%%T.exe
    if errorlevel 1 exit /b 1
    build\test_%%T.exe
    if errorlevel 1 exit /b 1
    echo %%T: PASS
)
for %%T in (submission upload_queue) do (
    cl /nologo /O2 /W4 /EHsc /std:c++17 /utf-8 /UNDEBUG /Fo"build\\" test_%%T.cpp build\upload-test.obj /Fe:build\test_%%T.exe /link winhttp.lib
    if errorlevel 1 exit /b 1
    build\test_%%T.exe
    if errorlevel 1 exit /b 1
    echo %%T: PASS
)
cl /nologo /O2 /W4 /EHsc /std:c++17 /utf-8 /UNDEBUG /Fo"build\\" test_upload_transport.cpp /Fe:build\test_upload_transport.exe
if errorlevel 1 exit /b 1
build\test_upload_transport.exe
if errorlevel 1 exit /b 1
echo upload_transport: PASS
echo All offline native tests passed. No network requests were made.
exit /b 0
