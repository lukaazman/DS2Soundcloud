@echo off
:: Fetches the pinned FFmpeg dev package (headers + import libs + DLLs)
:: used by do_build.bat. See README.md for what's pinned and why. Only
:: runs when vendor\ffmpeg\lib\avcodec.lib is missing, safe to call every
:: build, it's a no-op once vendored.
setlocal

set VER=n9.0
set PKG=ffmpeg-n9.0.2-982-g836df4e858-win64-lgpl-shared-9.0
set URL=https://github.com/BtbN/FFmpeg-Builds/releases/download/autobuild-2026-11-27-12-42/%PKG%.zip
set ZIPSHA256=ab4b0718084667b20f8f83b6c32e3f5d5c1b14274fffdb3b24da0eb62a7b1460
set DEST=%~dp0
set TMP=%DEST%_fetch_tmp

if exist "%DEST%lib\avcodec.lib" (
    echo [ffmpeg] already vendored, skipping fetch.
    exit /b 0
)

echo [ffmpeg] fetching %PKG%.zip ...
if exist "%DEST%_dl.zip" goto :have
curl -fL -o "%DEST%_dl.zip" "%URL%"
if errorlevel 1 (
    echo [ffmpeg] download failed.
    exit /b 1
)

:have
set ACTUAL_HASH=
for /f "skip=1 tokens=1" %%h in ('certutil -hashfile "%DEST%_dl.zip" SHA256') do (
    if not defined ACTUAL_HASH set ACTUAL_HASH=%%h
)
if /i not "%ACTUAL_HASH%"=="%ZIPSHA256%" (
    echo [ffmpeg] hash mismatch: got %ACTUAL_HASH%, expected %ZIPSHA256%
    del "%DEST%_dl.zip"
    exit /b 1
)

echo [ffmpeg] extracting...
if exist "%TMP%" rmdir /s /q "%TMP%"
mkdir "%TMP%"
tar -xf "%DEST%_dl.zip" -C "%TMP%"
if errorlevel 1 (
    echo [ffmpeg] extraction failed, need Windows 10 1803+ for tar.exe
    exit /b 1
)

if not exist "%DEST%include" mkdir "%DEST%include"
if not exist "%DEST%lib" mkdir "%DEST%lib"
if not exist "%DEST%bin" mkdir "%DEST%bin"

xcopy /e /y /i "%TMP%\%PKG%\include" "%DEST%include" >nul
copy /y "%TMP%\%PKG%\lib\avcodec.lib"      "%DEST%lib\" >nul
copy /y "%TMP%\%PKG%\lib\avformat.lib"     "%DEST%lib\" >nul
copy /y "%TMP%\%PKG%\lib\avutil.lib"       "%DEST%lib\" >nul
copy /y "%TMP%\%PKG%\lib\swresample.lib"   "%DEST%lib\" >nul
copy /y "%TMP%\%PKG%\bin\avcodec-63.dll"     "%DEST%bin\" >nul
copy /y "%TMP%\%PKG%\bin\avformat-63.dll"    "%DEST%bin\" >nul
copy /y "%TMP%\%PKG%\bin\avutil-61.dll"      "%DEST%bin\" >nul
copy /y "%TMP%\%PKG%\bin\swresample-7.dll"   "%DEST%bin\" >nul
copy /y "%TMP%\%PKG%\LICENSE.txt" "%DEST%LICENSE.txt" >nul

rmdir /s /q "%TMP%"
del "%DEST%_dl.zip"

echo [ffmpeg] vendored OK.
exit /b 0
