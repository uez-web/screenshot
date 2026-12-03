@echo off
setlocal
pushd "%~dp0"
call "%~dp0msvc-env.cmd"
if errorlevel 1 exit /b 1
if not exist build mkdir build
if not exist build\offline mkdir build\offline
copy /y src\translate_local.py build\offline\translate_local.py >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /utf-8 /EHsc /O2 /MT /DUNICODE /D_UNICODE src\windows_ocr.cpp /Fo:build\windows_ocr.obj /Fe:build\offline\screen-ocr.exe /link windowsapp.lib
if errorlevel 1 exit /b 1
rc /nologo /fo build\settings.res src\settings.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /utf-8 /EHsc /W4 /O2 /MT /DUNICODE /D_UNICODE /DNOMINMAX /D_WIN32_WINNT=0x0601 src\screen.cpp build\settings.res /Fo:build\screen.obj /Fe:build\SCREEN.exe /link /SUBSYSTEM:WINDOWS,6.01 user32.lib gdi32.lib gdiplus.lib shell32.lib comdlg32.lib ole32.lib advapi32.lib
exit /b %errorlevel%
