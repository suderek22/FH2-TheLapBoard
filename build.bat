@echo off
setlocal
set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined FH2MOD_SDK (echo Set FH2MOD_SDK to the FH2 Mod Platform SDK include directory. & exit /b 1)
if not exist "%VCVARS%" (echo Visual Studio C++ build tools not found. & exit /b 1)
if not exist "%FH2MOD_SDK%\fh2mod.h" (echo FH2 Mod Platform SDK header not found. & exit /b 1)
set "OUTPUT=build"
set "PREVIEW_FLAGS="
if not "%~1"=="" (
    if /I not "%~1"=="preview" (echo Usage: build.bat [preview] & exit /b 1)
    if not "%~2"=="" (echo Usage: build.bat [preview] & exit /b 1)
    set "OUTPUT=build\preview"
    set "PREVIEW_FLAGS=/DTHELAPBOARD_PREVIEW"
)
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1
if not exist "%OUTPUT%" mkdir "%OUTPUT%"
rc /nologo %PREVIEW_FLAGS% /fo "%OUTPUT%\version.res" version.rc
if errorlevel 1 exit /b 1
cl /nologo /LD /O2 /W4 /EHsc /std:c++17 /utf-8 %PREVIEW_FLAGS% /I"%FH2MOD_SDK%" /Fo"%OUTPUT%\\" TheLapBoard.cpp upload.cpp "%OUTPUT%\version.res" /Fe:"%OUTPUT%\TheLapBoard.dll" /link winhttp.lib /IMPLIB:"%OUTPUT%\TheLapBoard.lib"
exit /b %errorlevel%
