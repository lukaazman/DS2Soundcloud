@echo off
setlocal
cd /d "%~dp0"
call ..\tools\vsenv.bat
if not exist ..\obj mkdir ..\obj
cl /nologo /std:c++17 /EHsc /MD /Fo:..\obj\ /Fe:..\obj\sc_bridge_test.exe sc_bridge_test.cpp || exit /b 1
..\obj\sc_bridge_test.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /MD /I..\vendor\single_header /Fo:..\obj\ /Fe:..\obj\sc_art_test.exe sc_art_test.cpp || exit /b 1
..\obj\sc_art_test.exe || exit /b 1
node sc_artwork_test.js || exit /b 1
