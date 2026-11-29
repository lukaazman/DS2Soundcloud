@echo off
:: Builds out\ds2_musicplayer.asi (+ ffmpeg DLLs). Needs Visual Studio Build Tools (C++).
setlocal
cd /d "%~dp0"
call tools\vsenv.bat
if not exist vendor\ffmpeg\lib\avcodec.lib call vendor\ffmpeg\fetch.bat || exit /b 1
if not exist obj mkdir obj
if not exist out mkdir out

set MH=vendor\minhook
for %%f in (hook buffer trampoline) do if not exist obj\mh_%%f.obj cl /nologo /O2 /MD /I%MH%\include /c %MH%\src\%%f.c /Fo:obj\mh_%%f.obj || exit /b 1
if not exist obj\mh_hde64.obj cl /nologo /O2 /MD /I%MH%\include /c %MH%\src\hde\hde64.c /Fo:obj\mh_hde64.obj || exit /b 1
if not exist obj\bc7enc16.obj cl /nologo /O2 /MD /Ivendor\bc7enc16 /c vendor\bc7enc16\bc7enc16.c /Fo:obj\bc7enc16.obj || exit /b 1

cl /nologo /O2 /std:c++17 /EHsc /MD /I%MH%\include /Ivendor\single_header /Ivendor\ffmpeg\include /Ivendor\bc7enc16 /c src\ds2_musicplayer.cpp /Fo:obj\ds2_musicplayer.obj || exit /b 1
link /nologo /DLL /OUT:out\ds2_musicplayer.asi obj\ds2_musicplayer.obj obj\mh_hook.obj obj\mh_buffer.obj obj\mh_trampoline.obj obj\mh_hde64.obj obj\bc7enc16.obj kernel32.lib user32.lib /LIBPATH:vendor\ffmpeg\lib || exit /b 1
copy /Y vendor\ffmpeg\bin\*.dll out\ >nul
echo BUILD SUCCESS: out\ds2_musicplayer.asi
