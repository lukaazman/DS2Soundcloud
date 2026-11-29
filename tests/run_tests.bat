@echo off
setlocal
cd /d "%~dp0"
call ..\tools\vsenv.bat
if not exist ..\obj mkdir ..\obj
cl /nologo /std:c++17 /EHsc /MD /Fo:..\obj\ /Fe:..\obj\sc_bridge_test.exe sc_bridge_test.cpp || exit /b 1
..\obj\sc_bridge_test.exe
