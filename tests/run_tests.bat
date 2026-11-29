@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cl /nologo /std:c++17 /EHsc /MD /Fo:..\obj\ /Fe:..\obj\sc_bridge_test.exe sc_bridge_test.cpp || exit /b 1
..\obj\sc_bridge_test.exe
