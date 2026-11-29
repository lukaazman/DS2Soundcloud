# Builds the mod and helper and zips the release (the same zip goes to GitHub Releases and Nexus).
# Output: out\release\DS2-SoundCloud-Walkman-<version>.zip
param([string]$Version = '1.0.0')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$stage = "$root\out\release\stage"
$zip = "$root\out\release\DS2-SoundCloud-Walkman-$Version.zip"
$ual = 'https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/v10.0.5'

cmd /c "`"$root\build.bat`" 2>&1" | Out-Host; if ($LASTEXITCODE -ne 0) { throw 'mod build failed' }
dotnet build "$root\helper\Ds2ScHelper.csproj" -c Release -o "$root\out\helper" --nologo -v q; if ($LASTEXITCODE -ne 0) { throw 'helper build failed' }

Remove-Item "$root\out\release" -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory "$stage\Ds2ScHelper", "$root\out\ual" -Force | Out-Null
Invoke-WebRequest "$ual/Ultimate-ASI-Loader-NoPDB_x64.zip" -OutFile "$root\out\ual\ual.zip"
Expand-Archive "$root\out\ual\ual.zip" "$root\out\ual" -Force
Invoke-WebRequest 'https://raw.githubusercontent.com/ThirteenAG/Ultimate-ASI-Loader/master/license' -OutFile "$stage\LICENSE-UltimateASILoader.txt"

Copy-Item "$root\out\ds2_musicplayer.asi", "$root\out\*.dll" $stage       # mod + ffmpeg runtime
Copy-Item "$root\out\ual\dinput8.dll" "$stage\version.dll"                # Ultimate ASI Loader
Copy-Item "$root\vendor\ffmpeg\LICENSE.txt" "$stage\LICENSE-FFmpeg.txt"
Copy-Item "$root\LICENSE", "$root\README.md", "$root\CHANGELOG.md" $stage
foreach ($f in 'DS2SoundCloud.exe', 'DS2SoundCloud.exe.config', 'Microsoft.Web.WebView2.Core.dll',
               'Microsoft.Web.WebView2.WinForms.dll', 'WebView2Loader.dll') {
  Copy-Item "$root\out\helper\$f" "$stage\Ds2ScHelper\"
}
Compress-Archive -Path "$stage\*" -DestinationPath $zip -Force
"zip: $zip"
