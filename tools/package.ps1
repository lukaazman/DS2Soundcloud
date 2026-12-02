# Builds the mod and helper and writes two release zips (GitHub Releases and Nexus), both laid out
# relative to the game folder so they unzip or deploy (Vortex) straight next to DS2.exe:
#   Main - everything the mod needs: mod, ASI loader, SoundCloud helper, FFmpeg, license notices.
#   Full - Main plus the readme and changelog.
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
New-Item -ItemType Directory "$out\main\Ds2ScHelper", "$out\full", "$root\out\ual" -Force | Out-Null
Invoke-WebRequest "$ual/Ultimate-ASI-Loader-NoPDB_x64.zip" -OutFile "$root\out\ual\ual.zip"
Expand-Archive "$root\out\ual\ual.zip" "$root\out\ual" -Force
$ualLicense = (Invoke-WebRequest 'https://raw.githubusercontent.com/ThirteenAG/Ultimate-ASI-Loader/master/license' -UseBasicParsing).Content

# one license file, named so it never collides with another mod's files in the game folder
$notices = @(
  "DS2 SoundCloud Walkman (and the SD Card mod it is based on)`r`n`r`n" + (Get-Content "$root\LICENSE" -Raw),
  "Ultimate ASI Loader (version.dll)`r`n`r`n$ualLicense",
  "FFmpeg (avcodec, avformat, avutil, swresample DLLs), LGPL`r`n`r`n" + (Get-Content "$root\vendor\ffmpeg\LICENSE.txt" -Raw)
) -join "`r`n`r`n----------------------------------------`r`n`r`n"

Copy-Item "$root\out\ds2_musicplayer.asi", "$root\out\*.dll" "$out\main\"
Copy-Item "$root\out\ual\dinput8.dll" "$out\main\version.dll"
Set-Content "$out\main\DS2SoundCloud-LICENSES.txt" $notices -Encoding UTF8
foreach ($f in 'DS2SoundCloud.exe', 'Microsoft.Web.WebView2.Core.dll', 'Microsoft.Web.WebView2.WinForms.dll', 'WebView2Loader.dll') {
  Copy-Item "$root\out\helper\$f" "$out\main\Ds2ScHelper\"
}

Copy-Item "$out\main\*" "$out\full\" -Recurse
# the user guide without the developer-only Build section
$readme = (Get-Content "$root\README.md" -Raw) -replace '(?s)## Build\r?\n.*?(?=## )', ''
Set-Content "$out\full\DS2SoundCloud-README.txt" $readme -Encoding UTF8
Copy-Item "$root\CHANGELOG.md" "$out\full\DS2SoundCloud-CHANGELOG.txt"

foreach ($p in @{ main = ''; full = '-Full' }.GetEnumerator()) {
  [IO.Compression.ZipFile]::CreateFromDirectory("$out\$($p.Key)", "$out\DS2-SoundCloud-Walkman$($p.Value)-$Version.zip", 'Optimal', $false)
}
Get-ChildItem "$out\*.zip" | ForEach-Object { '{0}  {1:N1} MB' -f $_.Name, ($_.Length / 1MB) }
