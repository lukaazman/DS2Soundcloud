@echo off
:: Puts MSVC x64 on PATH unless cl.exe is already there (CI, Developer prompt).
where cl >nul 2>&1 && exit /b 0
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
"%VSW%" -latest -products * -property installationPath > "%TEMP%\ds2_vs.txt"
set /p VSDIR=<"%TEMP%\ds2_vs.txt"
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
