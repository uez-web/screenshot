@echo off
setlocal
pushd "%~dp0"
call "%~dp0msvc-env.cmd"
if errorlevel 1 exit /b 1
if not exist build mkdir build
if not exist build\offline mkdir build\offline
set "VEILSHOT_CMAKE=cmake.exe"
where cmake.exe >nul 2>nul
if errorlevel 1 set "VEILSHOT_CMAKE=%VSINSTALLDIR%Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
"%VEILSHOT_CMAKE%" -S src\qr -B build\qr-build -A x64 "-DVEILSHOT_OFFLINE_DIR=%CD%\build\offline"
if errorlevel 1 exit /b 1
"%VEILSHOT_CMAKE%" --build build\qr-build --config Release --target veilshot-qr --parallel
if errorlevel 1 exit /b 1
copy /y src\translate_local.py build\offline\translate_local.py >nul
if errorlevel 1 exit /b 1
copy /y src\ocr_local.py build\offline\ocr_local.py >nul
if errorlevel 1 exit /b 1
rc /nologo /fo build\settings.res src\settings.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /utf-8 /EHsc /W4 /O2 /MT /DUNICODE /D_UNICODE /DNOMINMAX /D_WIN32_WINNT=0x0601 src\veilshot.cpp build\settings.res /Fo:build\veilshot.obj /Fe:build\VeilShot.exe /link /SUBSYSTEM:WINDOWS,6.01 user32.lib gdi32.lib gdiplus.lib shell32.lib comdlg32.lib ole32.lib advapi32.lib
exit /b %errorlevel%
