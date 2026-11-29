@echo off
:: Local build for this fork. Differences vs do_build.bat: VS 18 BuildTools path,
:: output goes to out\ (nothing is copied into the game folder, DS2.exe is never killed).
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
if errorlevel 1 ( echo vcvars64 failed & exit /b 1 )

set MH=vendor\minhook
set MHSRC=%MH%\src
set MHINC=%MH%\include
set SH=vendor\single_header
set FF=vendor\ffmpeg
set B7=vendor\bc7enc16

if not exist obj mkdir obj
if not exist out mkdir out

if not exist obj\mh_hook.obj       cl /nologo /O2 /MD /I"%MHINC%" /c "%MHSRC%\hook.c"       /Fo:obj\mh_hook.obj       || exit /b 1
if not exist obj\mh_buffer.obj     cl /nologo /O2 /MD /I"%MHINC%" /c "%MHSRC%\buffer.c"     /Fo:obj\mh_buffer.obj     || exit /b 1
if not exist obj\mh_trampoline.obj cl /nologo /O2 /MD /I"%MHINC%" /c "%MHSRC%\trampoline.c" /Fo:obj\mh_trampoline.obj || exit /b 1
if not exist obj\mh_hde64.obj      cl /nologo /O2 /MD /I"%MHINC%" /c "%MHSRC%\hde\hde64.c"  /Fo:obj\mh_hde64.obj      || exit /b 1
if not exist obj\bc7enc16.obj      cl /nologo /O2 /MD /I"%B7%" /c "%B7%\bc7enc16.c"         /Fo:obj\bc7enc16.obj      || exit /b 1

cl /nologo /O2 /std:c++17 /EHsc /MD /I"%MHINC%" /I"%SH%" /I"%FF%\include" /I"%B7%" /c src\ds2_musicplayer.cpp /Fo:obj\ds2_musicplayer.obj || ( echo COMPILE FAILED & exit /b 1 )
link /nologo /DLL /OUT:out\ds2_musicplayer.asi obj\ds2_musicplayer.obj obj\mh_hook.obj obj\mh_buffer.obj obj\mh_trampoline.obj obj\mh_hde64.obj obj\bc7enc16.obj kernel32.lib user32.lib /LIBPATH:"%FF%\lib" || ( echo LINK FAILED & exit /b 1 )

copy /Y "%FF%\bin\*.dll" out\ >nul
echo === BUILD SUCCESS: out\ds2_musicplayer.asi ===
