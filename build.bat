@echo off
setlocal
set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined FH2MOD_SDK (echo Set FH2MOD_SDK to the FH2 Mod Platform SDK include directory. & exit /b 1)
if not exist "%VCVARS%" (echo Visual Studio C++ build tools not found. & exit /b 1)
if not exist "%FH2MOD_SDK%\fh2mod.h" (echo FH2 Mod Platform SDK header not found. & exit /b 1)
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1
if not exist build mkdir build
rc /nologo /fo build\version.res version.rc
if errorlevel 1 exit /b 1
cl /nologo /LD /O2 /W4 /EHsc /std:c++17 /utf-8 /I"%FH2MOD_SDK%" /Fo"build\\" TheLapBoard.cpp upload.cpp build\version.res /Fe:build\TheLapBoard.dll /link winhttp.lib /IMPLIB:build\TheLapBoard.lib
exit /b %errorlevel%
