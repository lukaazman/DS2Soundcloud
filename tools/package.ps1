# Builds the mod and helper and writes three release zips (GitHub Releases and Nexus), all laid out
# relative to the game folder so they unzip or deploy (Vortex) straight next to DS2.exe:
#   Lite   - main file: mod + ASI loader. Local wav/mp3/flac/ogg music; SoundCloud needs the helper.
#   Helper - optional: Ds2ScHelper only, for SoundCloud. Add it to Lite.
#   Full   - Lite + Helper + FFmpeg (m4a/opus/aac files and audio tags).
param([string]$Version = '1.0.0')
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root = Split-Path $PSScriptRoot -Parent
$out = "$root\out\release"
$ual = 'https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/v10.0.5'

cmd /c "`"$root\build.bat`" 2>&1" | Out-Host; if ($LASTEXITCODE -ne 0) { throw 'mod build failed' }
dotnet build "$root\helper\Ds2ScHelper.csproj" -c Release -o "$root\out\helper" --nologo -v q; if ($LASTEXITCODE -ne 0) { throw 'helper build failed' }

Remove-Item $out -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory "$out\lite", "$out\helper\Ds2ScHelper", "$out\full", "$root\out\ual" -Force | Out-Null
Invoke-WebRequest "$ual/Ultimate-ASI-Loader-NoPDB_x64.zip" -OutFile "$root\out\ual\ual.zip"
Expand-Archive "$root\out\ual\ual.zip" "$root\out\ual" -Force
$ualLicense = (Invoke-WebRequest 'https://raw.githubusercontent.com/ThirteenAG/Ultimate-ASI-Loader/master/license' -UseBasicParsing).Content

# one license file per package, named so it never collides with another mod's files in the game folder
$mit = Get-Content "$root\LICENSE" -Raw
function Licenses([string[]]$parts) { ($parts -join "`r`n`r`n----------------------------------------`r`n`r`n") }
$modText = "DS2 SoundCloud Walkman (and the SD Card mod it is based on)`r`n`r`n$mit"
$ualText = "Ultimate ASI Loader (version.dll)`r`n`r`n$ualLicense"
$ffText = "FFmpeg (avcodec, avformat, avutil, swresample DLLs), LGPL`r`n`r`n" + (Get-Content "$root\vendor\ffmpeg\LICENSE.txt" -Raw)

Copy-Item "$root\out\ds2_musicplayer.asi" "$out\lite\"
Copy-Item "$root\out\ual\dinput8.dll" "$out\lite\version.dll"
Set-Content "$out\lite\DS2SoundCloud-LICENSES.txt" (Licenses $modText, $ualText) -Encoding UTF8

foreach ($f in 'DS2SoundCloud.exe', 'Microsoft.Web.WebView2.Core.dll', 'Microsoft.Web.WebView2.WinForms.dll', 'WebView2Loader.dll') {
  Copy-Item "$root\out\helper\$f" "$out\helper\Ds2ScHelper\"
}
Set-Content "$out\helper\Ds2ScHelper\LICENSE.txt" $modText -Encoding UTF8

Copy-Item "$out\lite\*", "$out\helper\*" "$out\full\" -Recurse
Copy-Item "$root\out\*.dll" "$out\full\"
Set-Content "$out\full\DS2SoundCloud-LICENSES.txt" (Licenses $modText, $ualText, $ffText) -Encoding UTF8

foreach ($p in 'lite', 'helper', 'full') {
  $name = @{ lite = 'Lite'; helper = 'Helper'; full = 'Full' }[$p]
  # ZipFile writes '/' separators; Windows PowerShell's Compress-Archive writes backslashes, which some unzippers misread
  [IO.Compression.ZipFile]::CreateFromDirectory("$out\$p", "$out\DS2-SoundCloud-Walkman-$name-$Version.zip", 'Optimal', $false)
}
Get-ChildItem "$out\*.zip" | ForEach-Object { '{0}  {1:N1} MB' -f $_.Name, ($_.Length / 1MB) }
