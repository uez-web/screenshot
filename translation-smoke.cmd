@echo off
setlocal
pushd "%~dp0"
call "%~dp0msvc-env.cmd"
if errorlevel 1 exit /b 2
if not exist build\offline\veilshot-qr.exe exit /b 2
if not exist build\offline\ocr_local.py exit /b 2
if not exist build\offline\pp-ocrv6\runtime\rapidocr\models\PP-OCRv6_det_small.onnx exit /b 2
if not exist build\offline\pp-ocrv6\runtime\rapidocr\models\PP-OCRv6_rec_small.onnx exit /b 2
cl /nologo /std:c++17 /utf-8 /EHsc /O2 /MT /DUNICODE /D_UNICODE /DNOMINMAX src\translation_smoke.cpp /Fo:build\translation-smoke.obj /Fe:build\translation-smoke.exe /link gdi32.lib user32.lib
if errorlevel 1 exit /b 2
build\translation-smoke.exe
exit /b %errorlevel%
