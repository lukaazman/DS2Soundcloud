@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
if not exist ..\obj mkdir ..\obj
cl /nologo /std:c++17 /EHsc /MD /Fo:..\obj\ /Fe:..\obj\sc_e2e_test.exe sc_e2e_test.cpp || exit /b 1
