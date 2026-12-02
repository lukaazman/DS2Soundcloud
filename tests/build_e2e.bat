@echo off
setlocal
cd /d "%~dp0"
call ..\tools\vsenv.bat
if not exist ..\obj mkdir ..\obj
cl /nologo /std:c++17 /EHsc /MD /Fo:..\obj\ /Fe:..\obj\sc_e2e_test.exe sc_e2e_test.cpp /link winmm.lib || exit /b 1
