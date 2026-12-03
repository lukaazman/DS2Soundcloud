# Builds the mod and helper and writes the release zips (GitHub Releases and Nexus): mod, ASI loader,
# SoundCloud helper, FFmpeg and license notices, laid out relative to the game folder so they unzip or
# deploy (Vortex) straight next to DS2.exe. The readme and changelog stay on GitHub and the Nexus page.
#   main - audio-only FFmpeg DLLs from tools/ffmpeg-lite.sh, expected in out\ffmpeg-lite (CI builds them on Linux)
#   Full - same files with the standard FFmpeg build (vendor/ffmpeg)
param([string]$Version = '1.0.0')
$ErrorActionPreference = 'Stop'
[AppContext]::SetSwitch('Switch.System.IO.Compression.ZipFile.UseBackslash', $false)  # else Windows PowerShell 5.1 zips use backslashes, which Vortex and some unzippers misread
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root = Split-Path $PSScriptRoot -Parent
$out = "$root\out\release"
$ual = 'https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/v10.0.5'

cmd /c "`"$root\build.bat`" 2>&1" | Out-Host; if ($LASTEXITCODE -ne 0) { throw 'mod build failed' }
dotnet build "$root\helper\Ds2ScHelper.csproj" -c Release -o "$root\out\helper" --nologo -v q; if ($LASTEXITCODE -ne 0) { throw 'helper build failed' }

Remove-Item $out -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory "$out\full\Ds2ScHelper", "$root\out\ual" -Force | Out-Null
Invoke-WebRequest "$ual/Ultimate-ASI-Loader-NoPDB_x64.zip" -OutFile "$root\out\ual\ual.zip"
if ((Get-FileHash "$root\out\ual\ual.zip").Hash -ne '0F6DA6FDBE462986B788518D21EF43C79012059EF726266A1BC0F94168DD6C2E') { throw 'ASI loader download does not match the pinned hash' }
Expand-Archive "$root\out\ual\ual.zip" "$root\out\ual" -Force
$ualLicense = (Invoke-WebRequest 'https://raw.githubusercontent.com/ThirteenAG/Ultimate-ASI-Loader/v10.0.5/license' -UseBasicParsing).Content

# one license file, named so it never collides with another mod's files in the game folder
$notices = @(
  "DS2 SoundCloud Walkman (and the SD Card mod it is based on)`r`n`r`n" + (Get-Content "$root\LICENSE" -Raw),
  "Ultimate ASI Loader (version.dll)`r`n`r`n$ualLicense",
  "FFmpeg (avcodec, avformat, avutil, swresample DLLs), LGPL`r`n`r`n" + (Get-Content "$root\vendor\ffmpeg\LICENSE.txt" -Raw)
) -join "`r`n`r`n----------------------------------------`r`n`r`n"

if (-not (Test-Path "$root\out\ffmpeg-lite\avcodec-63.dll")) { throw 'out\ffmpeg-lite is empty: run tools/ffmpeg-lite.sh on Linux or take the ffmpeg-lite artifact from CI' }
Copy-Item "$root\out\ds2_musicplayer.asi", "$root\out\*.dll" "$out\full\"
Copy-Item "$root\out\ual\dinput8.dll" "$out\full\version.dll"
Set-Content "$out\full\DS2SoundCloud-LICENSES.txt" $notices -Encoding UTF8
foreach ($f in 'DS2SoundCloud.dll', 'Microsoft.Web.WebView2.Core.dll', 'Microsoft.Web.WebView2.WinForms.dll', 'WebView2Loader.dll') {
  Copy-Item "$root\out\helper\$f" "$out\full\Ds2ScHelper\"
}

Copy-Item "$out\full" "$out\main" -Recurse
Copy-Item "$root\out\ffmpeg-lite\*.dll" "$out\main\" -Force
$source = "`r`n`r`nThese FFmpeg DLLs are an audio-only build of FFmpeg commit 836df4e85894b757debe268f84ffc08c57623a73 " +
  "(https://github.com/FFmpeg/FFmpeg), configured by tools/ffmpeg-lite.sh in https://github.com/lukaazman/DS2Soundcloud."
Set-Content "$out\main\DS2SoundCloud-LICENSES.txt" ($notices + $source) -Encoding UTF8

[IO.Compression.ZipFile]::CreateFromDirectory("$out\main", "$out\DS2-SoundCloud-Walkman-$Version.zip", 'Optimal', $false)
[IO.Compression.ZipFile]::CreateFromDirectory("$out\full", "$out\DS2-SoundCloud-Walkman-Full-$Version.zip", 'Optimal', $false)
Get-ChildItem "$out\*.zip" | ForEach-Object { '{0}  {1:N1} MB' -f $_.Name, ($_.Length / 1MB) }
