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

cl /nologo /O2 /std:c++17 /EHsc /MD /I%MH%\include /Ivendor\single_header /Ivendor\ffmpeg\include /c src\ds2_musicplayer.cpp /Fo:obj\ds2_musicplayer.obj || exit /b 1
:: FFmpeg is delay-loaded: if its DLLs are missing the mod still runs (see FfmpegAvailable).
:: The vendored MinGW import libs cannot be delay-loaded, so MSVC ones are made from the DLL exports.
if not exist obj\avformat-63.lib powershell -NoProfile -Command "foreach ($d in 'avformat-63','avcodec-63','avutil-61','swresample-7') { $n = dumpbin /nologo /exports vendor\ffmpeg\bin\$d.dll | Select-String '^\s+\d+\s+[0-9A-F]+\s+[0-9A-F]{8}\s+(\S+)' | ForEach-Object { $_.Matches[0].Groups[1].Value }; Set-Content obj\$d.def (@(\"LIBRARY $d.dll\", 'EXPORTS') + $n); lib /nologo /def:obj\$d.def /machine:x64 /out:obj\$d.lib | Out-Null }" || exit /b 1
link /nologo /DLL /OUT:out\ds2_musicplayer.asi obj\ds2_musicplayer.obj obj\mh_hook.obj obj\mh_buffer.obj obj\mh_trampoline.obj obj\mh_hde64.obj kernel32.lib user32.lib obj\avformat-63.lib obj\avcodec-63.lib obj\avutil-61.lib obj\swresample-7.lib delayimp.lib /DELAYLOAD:avformat-63.dll /DELAYLOAD:avcodec-63.dll /DELAYLOAD:avutil-61.dll /DELAYLOAD:swresample-7.dll || exit /b 1
copy /Y vendor\ffmpeg\bin\*.dll out\ >nul
echo BUILD SUCCESS: out\ds2_musicplayer.asi
